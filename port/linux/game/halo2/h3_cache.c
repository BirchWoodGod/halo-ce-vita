/*
H3_CACHE.C

An MCC (PC) Halo 3 cache file read for the game (h3_cache.h).

The header (0x4000 bytes, little endian): 'head' (stored "daeh"), version
13; the tag names' count, data offset, data size and offsets' offset at
0x20/0x24/0x28/0x2C and the string ids' count, data offset, data size and
offsets' offset at 0x30/0x34/0x38/0x3C (offsets in the debug section: plus
its mask); the build at 0xA0, the name at 0xC0, the scenario's path at
0xE0; the tag section's virtual base (64-bit) at 0x2E0 and its index's
address at 0x2E8; the four sections' (debug, resource, tag, localization)
offset masks at 0x4CC and addresses and sizes at 0x4DC (a section's file
offset is its address plus its mask); 'foot' at 0x3FFC.
The index: the group count at 0, the groups' address (64-bit) at 8, the
tag count at 0x10, the tags' at 0x18. A group is 16 bytes, its tag first;
a tag 8: its group's index, salt, its 32-bit pointer (an address over 4).
The zone tag: resources at 0x64 (0x40 each: owner datum at 0xC, type at
0x12, control offset and size at 0x14/0x18, location at 0x22, root at
0x24, fixups at 0x28 - offset and value, 8 bytes each), the info (the
controls) size at 0x148 and pointer at 0x154. The play tag: the shared
files at 0x0C (0x108 each: a path first), pages at 0x18 (0x58 each: the
file at 4 - NONE this map, else a shared file's index - the offset in the
file's resource section at 8, compressed and uncompressed sizes at 0xC and
0x10: raw deflate when they differ), locations at 0x3C (0x10 each:
required and optional page, their offsets at 4 and 8).
A map built with the Editing Kit has no play tag's data: its zone holds
the same layout inline at 0x1C (the gestalt's layout table, the CC0 Halo 3
decomp's s_cache_file_resource_gestalt: zone 0x1C + k is the play tag's
+k), and its pages' offsets are the file's own, not the resource
section's (measured on the Workshop's maps: each page inflates to its size
at the offset alone, and none at the section's start plus the offset).
A page's codec is the signed byte at 3 (the layout table's codecs, the
decomp's s_cache_file_resource_gestalt): -1 stored, its two sizes equal,
read as it is; else raw deflate. A Workshop item's own shared.map may have
an all-zero section table (Joust): its stored pages' offsets count from the
header's end, inside the file (page_get). h3_cache_shared_pages_check reads
a sample of a map's pages in shared files before a Workshop map plays.
A string id's index is its low 19 bits, its set the 8 bits above them: the
sets' sizes are a table in the debug section (its count at 0x40, its offset
at 0x44); set 0's first size are the global table's first, set 0 past them
the global table's after every set, set n the global table's after sets 0
to n - 1. shared.map and campaign.map hold resources alone (no tags: their
tag fields 0): they are opened for their pages only.
*/

/* ---------- headers */

#include "h3_cache.h"
#include "../halo3/h3_tags.h"
#include "h3_x360.h"
#include "h3_map_variant.h"
#include "h2_workshop_maps.h"
#ifdef HALO_REACH
#include "../reach/reach_cache.h"
#endif
#include "../../../third_party/zlib/zlib_prefixed.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#undef malloc
#undef free
#undef realloc
#undef calloc

/* (h3_cache_pages_read's kept pages) a page's inflated bytes, tens of
megabytes to a hundred and more, are the C library's: the 64-bit builds' heap
in the Xbox address space below is for what 32-bit fields point to, and a
page held there would take its room */
static void *kept_bytes_alloc(size_t size)
{
	return malloc(size);
}

static void kept_bytes_free(void *pointer)
{
	free(pointer);
}

#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */

/* (h3up: the Vita tier - what a Halo 3 level's make allocates is the
builder's own heap's, user RAM outside newlib's 48 MB C heap, as Halo 2's
make's: h2_build_heap.h; the desktop's PC tier as before) */
#define H2_BUILD_HEAP_WRAP
#include "h2_build_heap.h"

#define H3_ALIGN __attribute__((force_align_arg_pointer))

void platform_log(char const *format, ...);

/* ---------- constants */

/* where the bytes of replaced blocks (h3_cache_overlay_block) are read: addresses no tag section reaches */
#define H3_OVERLAY_BASE 0xE0000000UL

enum
{
	H3_HEADER_SIGNATURE = 0x68656164,  /* 'head' */
	H3_FOOTER_SIGNATURE = 0x666F6F74,  /* 'foot' */
	H3_MAXIMUM_TAGS = 0x10000,
	H3_MAXIMUM_NAME_BYTES = 16 * 1024 * 1024,
	H3_MAXIMUM_STRINGS = 0x40000,
	H3_MAXIMUM_SHARED = 8,
	H3_BLOCK_SIZE = 0x10000,
	H3_BLOCK_SLOTS = 64,
	H3_SCRATCH_SLOTS = 32,
	H3_ZONE_RESOURCE_SIZE = 0x40,
	H3_PLAY_PAGE_SIZE = 0x58,
	H3_PLAY_LOCATION_SIZE = 0x10,
	H3_PLAY_SHARED_SIZE = 0x108,
	H3_WINDOW = 0x10000,
	H3_STRING_SET_MAXIMUM = 16,
	/* (the room for them: Reach's maps have more, reach_cache.h) */
#ifdef HALO_REACH
	H3_STRING_SET_ROOM = REACH_STRING_SET_MAXIMUM,
#else
	H3_STRING_SET_ROOM = H3_STRING_SET_MAXIMUM,
#endif
	/* (a page read where it is used: h3_cache_page_range_read) its access
	points' spacing in its uncompressed bytes, and a point's window - the
	deflate stream's dictionary, the 32 KB of output before it */
	H3_ACCESS_SPAN = 1 << 20,
	H3_ACCESS_WINDOW = 32768,
	H3_ACCESS_PAGES_MAXIMUM = 4096,
	/* (h3_cache_pages_read) the pages it keeps access points of: those of
	more bytes than this */
	H3_ACCESS_PAGE_LEAST = 4 << 20,
	/* (h3_cache_pages_read) the pages kept inflated at once */
	H3_KEPT_MAXIMUM = 16,
};

/* ---------- structures */

/* a map file's header, as far as reading its sections goes */
struct h3_file
{
	FILE *file;
	boolean x360;               /* the Xbox 360's (version 11, big-endian: h3_x360.h) */
	boolean reach;              /* Reach's (reach_cache.h: only with configure.py --reach and HALO_REACH=1) */
	unsigned long pointer_bias; /* what a tag pointer's address adds: Reach's (reach_cache.h), else 0 */
	unsigned long file_size;
	unsigned long section_offset[4];
	unsigned long section_size[4];
	unsigned long masks[4];
};

struct h3_cache
{
	char directory[H3_CACHE_NAME_SIZE];
	char name[32];
	char scenario[H3_CACHE_NAME_SIZE];
	struct h3_file map;
	unsigned long long virtual_base;
	/* (an Xbox 360 map: its tag section rebuilt in MCC's layout, in memory;
	ODST's, build 13895, by ODST's tables into MCC ODST's: h3x_header_is_odst) */
	boolean x360;
	boolean x360_odst;
	/* (an Xbox 360 map) the CRC-32 of its header's signature, which a map variant saved on it keeps */
	unsigned long signature_hash;
	struct h3x_section x;
	boolean x_shared;       /* (x.data is the shared translation's: x360_shared) */
	long resource_type_count;
	char resource_types[16][64];

	long tag_count;
	unsigned long *tag_groups;      /* each tag's group tag */
	unsigned long *tag_addresses;   /* each tag's address, 0 none */
	char *names;
	unsigned long names_size;
	long *name_offsets;

	char *strings;
	unsigned long strings_size;
	long *string_offsets;
	long string_count;

	/* (h3_cache_locale_text) the English strings of the localization section,
	read at the first one asked for: each entry's string id and its text's
	offset in the data */
	boolean locale_tried;
	long locale_count;
	unsigned long *locale_ids;
	unsigned long *locale_offsets;
	char *locale_data;
	unsigned long locale_size;
	unsigned long string_sets[H3_STRING_SET_ROOM];
	long string_set_count;

	/* (h3_cache_overlay_block) tag blocks given other elements for this cache's readers: the block at
	address has count elements whose bytes are data, read at the addresses from base on (past any tag
	section's) */
	struct h3_overlay
	{
		unsigned long address;
		long count;
		unsigned char *data;
		unsigned long base, size;
	} overlays[H3_OVERLAY_MAXIMUM];
	long overlay_count;
	unsigned long overlay_next;

	/* the tag section's blocks read so far */
	/* (h3_tags.h) the tag section in place - MCC's mapped from the file,
	the 360's its translation - and its tag table; in_place: the reads
	below are served from it (HALO_H3_MAPPED_TAGS=0: from the blocks, as
	before, to compare) */
	struct native_file_map section_map;
	struct native_tags tags;
	boolean tags_ready;
	boolean in_place;
	unsigned char const *section;

	struct h3_block
	{
		unsigned long index;   /* the block's number + 1, 0 empty */
		unsigned long age;
		unsigned char *data;
	} blocks[H3_BLOCK_SLOTS];
	unsigned long clock;
	unsigned char *scratch[H3_SCRATCH_SLOTS];
	unsigned long scratch_size[H3_SCRATCH_SLOTS];
	long scratch_next;

	/* the resources */
	unsigned long resources;        /* zone's resources' address */
	long resource_count;
	unsigned long info_address;
	unsigned long info_size;
	unsigned long pages;
	long page_count;
	boolean pages_in_file;          /* (the zone's layout: the pages' offsets the file's) */
	unsigned long locations;
	long location_count;
	unsigned long sizes;            /* (the play tag's part sizes: 0x24, 0x10 each) */
	long size_count;
	long shared_count;
	char shared_names[H3_MAXIMUM_SHARED][64];
	struct h3_file shared[H3_MAXIMUM_SHARED];
	boolean shared_tried[H3_MAXIMUM_SHARED];

	/* (h3_cache_page_range_read) each raw deflate page read where it is
	used: the places its inflating can begin again, in the order of its
	output (zlib's zran.c, the access points of a deflate stream: a block's
	end, the bits of its last byte already used, the window before it) */
	struct h3_access
	{
		long page;
		long count, capacity;
		struct h3_access_point
		{
			unsigned long out;          /* its uncompressed offset */
			unsigned long in;           /* its compressed offset (the byte its bits are in when bits) */
			int bits;                   /* bits of the byte before in still to be used */
			unsigned long window_size;  /* the window's bytes (less than H3_ACCESS_WINDOW near the page's start) */
			unsigned char *window;
		} *points;
	} *access;
	long access_count;
	unsigned long access_bytes;         /* (the log) the points' windows */
	unsigned long long access_inflated; /* (the log) bytes inflated by the range reads */
	/* (h3_cache_pages_read) large raw deflate pages kept inflated as far as
	they have been read, their stream held open to go on from there */
	struct h3_kept
	{
		long page;
		unsigned char *data;        /* the page's uncompressed size, made to made */
		unsigned long size, made;
		unsigned long read;         /* its compressed bytes read */
		unsigned long age;
		boolean open, failed;
		z_stream stream;
		unsigned char *in;
	} kept[H3_KEPT_MAXIMUM];
	long kept_count;
	unsigned long kept_clock;
	unsigned long long kept_bytes;
	unsigned long long kept_served;     /* (the log) bytes given from them */
	/* (the log) h3_cache_pages_read's bytes inflated, and the bytes it went past
	at an access point without inflating them */
	unsigned long long pages_inflated, pages_skipped;
};

/* ---------- the recorder (h3_cache_record_begin) */

static struct
{
	struct h3_cache const *cache;
	pthread_t thread;
	struct h3_cache_note *notes;
	long count, capacity;
	boolean failed;
} record;
static int volatile recording;
static pthread_mutex_t record_lock = PTHREAD_MUTEX_INITIALIZER;

/* (a reader's call) one more note, if this thread's reads of cache are noted:
a range that meets the last one's end is that one grown */
H3_ALIGN static void record_note(struct h3_cache const *cache, unsigned int kind, unsigned long a, unsigned long b)
{
	struct h3_cache_note *last;

	if (!recording || record.cache != cache || !pthread_equal(pthread_self(), record.thread) || record.failed)
		return;
	last = record.count ? &record.notes[record.count - 1] : NULL;
	if (last && last->kind == kind && kind == H3_CACHE_NOTE_RANGE && a >= last->a && a <= (unsigned long)last->a + last->b)
	{
		if (a + b > (unsigned long)last->a + last->b)
			last->b = (unsigned int)(a + b - last->a);
		return;
	}
	if (last && last->kind == kind && last->a == a && last->b == b)
		return;
	if (record.count >= record.capacity)
	{
		long capacity = record.capacity ? 2 * record.capacity : 4096;
		struct h3_cache_note *grown = realloc(record.notes, (size_t)capacity * sizeof(*grown));

		if (!grown)
		{
			record.failed = TRUE;
			return;
		}
		record.notes = grown;
		record.capacity = capacity;
	}
	record.notes[record.count].kind = kind;
	record.notes[record.count].a = (unsigned int)a;
	record.notes[record.count].b = (unsigned int)b;
	record.count++;
}

/* ---------- private code */

struct h3_access;
H3_ALIGN static struct h3_access *access_of(struct h3_cache *cache, long page);
H3_ALIGN static void kept_let_go_all(struct h3_cache *cache);
H3_ALIGN static void access_add(struct h3_cache *cache, struct h3_access *a, unsigned long out, unsigned long in, int bits,
	unsigned char const *circle, unsigned long circle_at);

H3_ALIGN static void section_map(struct h3_cache *cache, char const *path);
H3_ALIGN static void tags_table_mcc(struct h3_cache *cache, long group_count, unsigned long groups, unsigned long instances);
H3_ALIGN static void tags_table_x360(struct h3_cache *cache, unsigned char const *header);

H3_ALIGN static unsigned long le32(unsigned char const *p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

H3_ALIGN static unsigned long be32(unsigned char const *p)
{
	return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) | ((unsigned long)p[2] << 8) | (unsigned long)p[3];
}

H3_ALIGN static unsigned long long le64(unsigned char const *p)
{
	return (unsigned long long)le32(p) | ((unsigned long long)le32(p + 4) << 32);
}

H3_ALIGN static void why_set(char *why, long why_size, char const *text)
{
	if (why && why_size > 0)
	{
		strncpy(why, text, why_size - 1);
		why[why_size - 1] = 0;
	}
}

/* (Halo 3's CRC-32: from all ones, not inverted at the end) */
H3_ALIGN static unsigned long h3_cache_signature_crc(unsigned char const *bytes, unsigned long size)
{
	unsigned long crc = 0xFFFFFFFFUL, k;
	int bit;

	for (k = 0; k < size; k++)
	{
		crc ^= bytes[k];
		for (bit = 0; bit < 8; bit++)
			crc = crc & 1 ? (crc >> 1) ^ 0xEDB88320UL : crc >> 1;
	}
	return crc & 0xFFFFFFFFUL;
}

/* a file's position set to offset: up to 4 GB (a page's offset is 32 bits),
past the 2 GB a 32-bit long can seek to - 2 of the 710 Workshop maps
surveyed, and 3 items' shared.map, are larger) */
H3_ALIGN static boolean file_seek(FILE *file, unsigned long long offset)
{
#ifdef _WIN32
	return _fseeki64(file, (long long)offset, SEEK_SET) == 0;
#else
	/* (the C library's long: 64 bits on the 64-bit desktops, which this
	file's own long, made 32 bits there, is not) */
	return fseek(file, (long long)offset, SEEK_SET) == 0;
#endif
}

H3_ALIGN static boolean file_read_at(FILE *file, unsigned long offset, void *out, unsigned long size)
{
	return file_seek(file, offset) && fread(out, 1, size, file) == size;
}

/* a map's header read and checked: its sections */
H3_ALIGN static boolean file_open(struct h3_file *f, char const *path, unsigned char *header)
{
	int i;

	memset(f, 0, sizeof(*f));
	f->file = fopen(path, "rb");
	if (!f->file)
		return FALSE;
	if (fseek(f->file, 0, SEEK_END) != 0)
		goto failed;
	/* (4 GB at most: a page's offset is 32 bits) */
	{
#ifdef _WIN32
		long long end = _ftelli64(f->file);
#else
		long long end = (long long)ftell(f->file);
#endif

		if (end < 0 || end > 0xFFFFFFFFLL)
			goto failed;
		f->file_size = (unsigned long)end;
	}
	if (f->file_size < H3_CACHE_HEADER_SIZE || !file_read_at(f->file, 0, header, H3_CACHE_HEADER_SIZE))
		goto failed;
	/* (the Xbox 360's: 'head' big-endian, version 11, 'foot' at 0x2FFC; its
	sections' masks at 0x46C, addresses and sizes at 0x47C) */
	if (be32(header) == H3_HEADER_SIGNATURE && be32(header + 4) == H3X_VERSION &&
		be32(header + H3X_HEADER_SIZE - 4) == H3_FOOTER_SIGNATURE)
	{
		f->x360 = TRUE;
		for (i = 0; i < 4; i++)
		{
			f->masks[i] = be32(header + 0x46C + 4 * i);
			f->section_size[i] = be32(header + 0x480 + 8 * i);
			f->section_offset[i] = (be32(header + 0x47C + 8 * i) + f->masks[i]) & 0xFFFFFFFFUL;
			if (f->section_size[i] && (f->section_offset[i] > f->file_size ||
				f->section_size[i] > f->file_size - f->section_offset[i]))
			{
				goto failed;
			}
		}
		return TRUE;
	}
#ifdef HALO_REACH
	/* (Reach's: Halo 3's header with no 'foot' there, and its own at 0x9FFC: reach_cache.h) */
	{
		unsigned char foot[4];

		f->reach = (boolean)(reach_header_is_reach(header, H3_CACHE_HEADER_SIZE) &&
			file_read_at(f->file, REACH_FOOTER_OFFSET, foot, sizeof(foot)) && reach_footer_is_reach(foot));
	}
	f->pointer_bias = f->reach ? REACH_POINTER_BIAS : 0;
#endif
	if (le32(header) != H3_HEADER_SIGNATURE ||
		le32(header + 4) != H3_CACHE_VERSION || (le32(header + 0x3FFC) != H3_FOOTER_SIGNATURE && !f->reach))
	{
		goto failed;
	}
	for (i = 0; i < 4; i++)
	{
		f->masks[i] = le32(header + 0x4CC + 4 * i);
		f->section_size[i] = le32(header + 0x4E0 + 8 * i);
		f->section_offset[i] = (le32(header + 0x4DC + 8 * i) + f->masks[i]) & 0xFFFFFFFFUL;
		if (f->section_size[i] && (f->section_offset[i] > f->file_size ||
			f->section_size[i] > f->file_size - f->section_offset[i]))
		{
			goto failed;
		}
	}
	return TRUE;

failed:
	fclose(f->file);
	f->file = NULL;
	return FALSE;
}

H3_ALIGN static void file_close(struct h3_file *f)
{
	if (f->file)
		fclose(f->file);
	f->file = NULL;
}

/* the tag section's block number index, read if it is not there */
H3_ALIGN static unsigned char const *block_get(struct h3_cache *cache, unsigned long index)
{
	long i, oldest = 0;
	struct h3_block *b;
	unsigned long size;

	for (i = 0; i < H3_BLOCK_SLOTS; i++)
	{
		if (cache->blocks[i].index == index + 1)
		{
			cache->blocks[i].age = ++cache->clock;
			return cache->blocks[i].data;
		}
		if (cache->blocks[i].age < cache->blocks[oldest].age)
			oldest = i;
	}
	b = &cache->blocks[oldest];
	if (!b->data && !(b->data = malloc(H3_BLOCK_SIZE)))
		return NULL;
	size = cache->map.section_size[2] - index * H3_BLOCK_SIZE;
	if (size > H3_BLOCK_SIZE)
		size = H3_BLOCK_SIZE;
	b->index = 0;
	if (!file_read_at(cache->map.file, cache->map.section_offset[2] + index * H3_BLOCK_SIZE, b->data, size))
		return NULL;
	b->index = index + 1;
	b->age = ++cache->clock;

	return b->data;
}

/* a 32-bit tag pointer as an address (NONE: not in the section) */
H3_ALIGN static unsigned long address_of_pointer(struct h3_cache const *cache, unsigned long pointer)
{
	unsigned long long va = ((unsigned long long)pointer << 2) + (pointer ? cache->map.pointer_bias : 0);

	if (!pointer || va < cache->virtual_base || va - cache->virtual_base >= cache->map.section_size[2])
		return 0xFFFFFFFFUL;
	return (unsigned long)(va - cache->virtual_base);
}

/* a shared map's file (its index in the play tag's list), opened once */
H3_ALIGN static struct h3_file *shared_file(struct h3_cache *cache, long index)
{
	if (index < 0 || index >= cache->shared_count)
		return NULL;
	if (!cache->shared_tried[index])
	{
		char path[H3_CACHE_NAME_SIZE + 80];
		unsigned char *header = malloc(H3_CACHE_HEADER_SIZE);

		cache->shared_tried[index] = TRUE;
		/* (an MCC Workshop item's map: its item's own shared.map and
		campaign.map when it ships them, else MCC's, h2_workshop_maps.h) */
		snprintf(path, sizeof(path), "%s%s", h3_workshop_shared_folder(cache->directory, cache->shared_names[index]),
			cache->shared_names[index]);
		if (!header || !file_open(&cache->shared[index], path, header))
			memset(&cache->shared[index], 0, sizeof(cache->shared[index]));
		free(header);
	}

	return cache->shared[index].file ? &cache->shared[index] : NULL;
}

/* whether a file's section table is all zero (an Editing Kit item's own
shared.map: its pages at file offsets anywhere past the header) */
H3_ALIGN static boolean file_sections_empty(struct h3_file const *f)
{
	int i;

	for (i = 0; i < 4; i++)
	{
		if (f->section_offset[i] || f->section_size[i])
			return FALSE;
	}
	return TRUE;
}

/* the page's file, where its data starts in it, its sizes. A page's codec
index is its byte at 3 (the layout table's codecs block, the CC0 Halo 3
decomp's s_cache_file_resource_layout_table): -1, none, a page stored as it
is, whose packed size must be its size. In the zone's layout (an Editing
Kit map's) every page's offset is a file offset: the map's own pages and a
shared file's inside that file's resource section, or, in a shared file
whose section table is all zero, after its header: the offset counts from
the header's end, 0x4000, and the page may lie anywhere up to the file's
end (the survey's Ultimate Smash and Joust; Joust's 4-byte pages at 0 and
0x58000 are the 1-pixel bitmaps 404040ff and ffffffff at 0x4000 and
0x5C000, where at the file's own offsets they would be its header and
zeros) */
H3_ALIGN static boolean page_get(struct h3_cache *cache, long page, struct h3_file **file, unsigned long *offset,
	unsigned long *compressed, unsigned long *size)
{
	unsigned char const *p;
	short shared;

	if (page < 0 || page >= cache->page_count)
		return FALSE;
	p = h3_cache_at(cache, cache->pages + H3_PLAY_PAGE_SIZE * page, H3_PLAY_PAGE_SIZE);
	if (!p)
		return FALSE;
	shared = (short)(p[4] | (p[5] << 8));
	*file = shared < 0 ? &cache->map : shared_file(cache, shared);
	if (!*file)
		return FALSE;
	*compressed = le32(p + 0xC);
	*size = le32(p + 0x10);
	if (!cache->x360 && (signed char)p[3] < 0 && *compressed != *size)
		return FALSE;
	if (cache->pages_in_file)
	{
		unsigned long at = le32(p + 8);

		if (shared >= 0 && file_sections_empty(*file))
		{
			if ((*file)->file_size < H3_CACHE_HEADER_SIZE || at > (*file)->file_size - H3_CACHE_HEADER_SIZE ||
				*compressed > (*file)->file_size - H3_CACHE_HEADER_SIZE - at)
			{
				return FALSE;
			}
			*offset = H3_CACHE_HEADER_SIZE + at;
			return TRUE;
		}
		else if (at < (*file)->section_offset[1] || at - (*file)->section_offset[1] > (*file)->section_size[1] ||
			*compressed > (*file)->section_size[1] - (at - (*file)->section_offset[1]))
		{
			return FALSE;
		}
		*offset = at;
		return TRUE;
	}
	*offset = (*file)->section_offset[1] + le32(p + 8);
	if (le32(p + 8) > (*file)->section_size[1] || *compressed > (*file)->section_size[1] - le32(p + 8))
		return FALSE;

	return TRUE;
}

/* (h3_cache_shared_pages_check) a page's raw deflate stream inflated from
the file, its first `most` bytes of output at most: whether it inflates
cleanly to its size (or, cut short at most, as far as that) */
H3_ALIGN static boolean page_inflates(struct h3_file *file, unsigned long offset, unsigned long compressed, unsigned long size,
	unsigned long most)
{
	enum { IN = 0x10000, OUT = 0x40000 };
	unsigned char *in = malloc(IN), *out = malloc(OUT);
	unsigned long read = 0, made = 0, want = size < most ? size : most;
	z_stream stream;
	boolean ok = FALSE;
	int status = Z_OK;

	memset(&stream, 0, sizeof(stream));
	if (!in || !out || inflateInit2(&stream, -15) != Z_OK)
	{
		free(in);
		free(out);
		return FALSE;
	}
	if (!file_seek(file->file, offset))
		goto done;
	while (made < want && status != Z_STREAM_END)
	{
		if (stream.avail_in == 0)
		{
			unsigned long n = compressed - read < IN ? compressed - read : IN;

			if (!n || fread(in, 1, n, file->file) != n)
				goto done;
			read += n;
			stream.next_in = in;
			stream.avail_in = (uInt)n;
		}
		stream.next_out = out;
		stream.avail_out = OUT;
		status = inflate(&stream, Z_NO_FLUSH);
		if (status != Z_OK && status != Z_STREAM_END)
			goto done;
		made += OUT - stream.avail_out;
	}
	/* (whole: it ends exactly at its size; cut short: it got that far) */
	ok = want < size ? made >= want : status == Z_STREAM_END && made == size;

done:
	inflateEnd(&stream);
	free(in);
	free(out);
	return ok;
}

H3_ALIGN static int request_compare(void const *a, void const *b)
{
	struct h3_page_request const *x = *(struct h3_page_request * const *)a;
	struct h3_page_request const *y = *(struct h3_page_request * const *)b;

	if (x->page != y->page)
		return x->page < y->page ? -1 : 1;
	if (x->offset != y->offset)
		return x->offset < y->offset ? -1 : 1;
	/* (two reads of the same bytes - a bitmap's tinted copies - in the
	order they were asked for: qsort's order of equals is the C library's
	own, and a Mac made a level's bitmaps in another order than a Linux
	server, their tags naming other offsets, #4383) */
	return x < y ? -1 : x > y ? 1 : 0;
}

/* the bytes [at, at + size) of a page's data given to the requests that
want them (sorted by offset: first the first that may); a request's buffer
made as its first byte comes (FALSE: no memory for one) */
H3_ALIGN static boolean requests_feed(struct h3_page_request **requests, long count, long *first, unsigned long at,
	unsigned char const *data, unsigned long size, boolean scratch)
{
	long i;

	for (i = *first; i < count; i++)
	{
		struct h3_page_request *r = requests[i];
		unsigned long lo, hi;

		if (r->offset >= at + size)
			break;
		if (r->got || r->offset + r->size <= at)
		{
			if (i == *first && (r->got || r->offset + r->size <= at))
				(*first)++;
			continue;
		}
		lo = r->offset > at ? r->offset : at;
		hi = r->offset + r->size < at + size ? r->offset + r->size : at + size;
		if (!r->out && !(r->out = scratch ? h2_heap_scratch_malloc(r->size + 1) : malloc(r->size + 1)))
			return FALSE;
		memcpy(r->out + (lo - r->offset), data + (lo - at), hi - lo);
		if (hi == r->offset + r->size)
		{
			r->got = TRUE;
			if (r->done)
				r->done(r->context, r);
		}
	}
	return TRUE;
}

/* one translation of a 360 map's tag section shared by the caches open on
it at once: the level keeps one open for its native bitmaps' reads while a
structure BSP's part is made on the worker with another. Each made its own
(the section read whole, ~50 MB, and its translation, ~52 MB): 020_base's
parts past the fifth failed "out of memory for its tags" in the 32-bit
process, and the mission went back to the menu. The translation is read
only once made. HALO_H3_SHARED_TAGS=0: each its own, as before */
static struct
{
	char name[32];
	unsigned long section_size, section_offset;
	boolean odst;
	unsigned char *data;
	unsigned long size;
	long tag_count, map_tag_count, untranslated;
	unsigned long *tag_groups, *tag_addresses;
	long references;
} x360_shared;
static pthread_mutex_t x360_shared_lock = PTHREAD_MUTEX_INITIALIZER;

H3_ALIGN static boolean x360_shared_wanted(void)
{
	char const *setting = getenv("HALO_H3_SHARED_TAGS");

	return !(setting && !atoi(setting));
}

/* (open_x360) the shared translation of this map taken, if there is one */
H3_ALIGN static boolean x360_shared_take(struct h3_cache *cache)
{
	boolean taken = FALSE;

	if (!x360_shared_wanted())
		return FALSE;
	pthread_mutex_lock(&x360_shared_lock);
	if (x360_shared.data && !strcmp(x360_shared.name, cache->name) && x360_shared.odst == cache->x360_odst &&
		x360_shared.section_size == cache->map.section_size[2] && x360_shared.section_offset == cache->map.section_offset[2])
	{
		unsigned long *groups = malloc((size_t)x360_shared.tag_count * sizeof(unsigned long) + 4);
		unsigned long *addresses = malloc((size_t)x360_shared.tag_count * sizeof(unsigned long) + 4);

		if (groups && addresses)
		{
			memcpy(groups, x360_shared.tag_groups, (size_t)x360_shared.tag_count * sizeof(unsigned long));
			memcpy(addresses, x360_shared.tag_addresses, (size_t)x360_shared.tag_count * sizeof(unsigned long));
			cache->x.data = x360_shared.data;
			cache->x.size = x360_shared.size;
			cache->x.tag_count = x360_shared.tag_count;
			cache->x.map_tag_count = x360_shared.map_tag_count;
			cache->x.untranslated = x360_shared.untranslated;
			cache->x.tag_groups = groups;
			cache->x.tag_addresses = addresses;
			cache->x_shared = TRUE;
			x360_shared.references++;
			taken = TRUE;
		}
		else
		{
			free(groups);
			free(addresses);
		}
	}
	pthread_mutex_unlock(&x360_shared_lock);
	if (taken)
		platform_log("h3 cache: %s: the tag section's translation shared with the cache already open (%lu KB not made again)", cache->name,
			cache->x.size / 1024);
	return taken;
}

/* (open_x360, a translation just made) kept to share, when none is */
H3_ALIGN static void x360_shared_offer(struct h3_cache *cache, unsigned long section_size, unsigned long section_offset)
{
	if (!x360_shared_wanted())
		return;
	pthread_mutex_lock(&x360_shared_lock);
	if (x360_shared.references == 0 && !x360_shared.data)
	{
		unsigned long *groups = malloc((size_t)cache->x.tag_count * sizeof(unsigned long) + 4);
		unsigned long *addresses = malloc((size_t)cache->x.tag_count * sizeof(unsigned long) + 4);

		if (groups && addresses)
		{
			memcpy(groups, cache->x.tag_groups, (size_t)cache->x.tag_count * sizeof(unsigned long));
			memcpy(addresses, cache->x.tag_addresses, (size_t)cache->x.tag_count * sizeof(unsigned long));
			memcpy(x360_shared.name, cache->name, sizeof(x360_shared.name));
			x360_shared.section_size = section_size;
			x360_shared.section_offset = section_offset;
			x360_shared.odst = cache->x360_odst;
			x360_shared.data = cache->x.data;
			x360_shared.size = cache->x.size;
			x360_shared.tag_count = cache->x.tag_count;
			x360_shared.map_tag_count = cache->x.map_tag_count;
			x360_shared.untranslated = cache->x.untranslated;
			x360_shared.tag_groups = groups;
			x360_shared.tag_addresses = addresses;
			x360_shared.references = 1;
			cache->x_shared = TRUE;
		}
		else
		{
			free(groups);
			free(addresses);
		}
	}
	pthread_mutex_unlock(&x360_shared_lock);
}

/* (h3_cache_close) a cache's hold on the shared translation let go. The
last one's is kept (parked, no references) for the same map's next cache -
a mission's level made again on another structure BSP closes its cache and
opens one: 030_outskirts's remake on BSP 5 found no 50 MB block left in the
32-bit heap -; it is freed when another map's cache is opened
(x360_shared_drop_other) */
H3_ALIGN static void x360_shared_release(struct h3_cache *cache)
{
	if (!cache->x_shared)
		return;
	pthread_mutex_lock(&x360_shared_lock);
	if (x360_shared.references > 0)
		x360_shared.references--;
	pthread_mutex_unlock(&x360_shared_lock);
	cache->x.data = NULL;
	cache->x_shared = FALSE;
}

/* (open_x360, before reading another map's tag section) a parked
translation of another map freed */
H3_ALIGN static void x360_shared_drop_other(struct h3_cache *cache)
{
	unsigned char *data = NULL;
	unsigned long *groups = NULL, *addresses = NULL;

	pthread_mutex_lock(&x360_shared_lock);
	if (x360_shared.data && x360_shared.references == 0 &&
		(strcmp(x360_shared.name, cache->name) || x360_shared.odst != cache->x360_odst || x360_shared.section_size != cache->map.section_size[2] ||
		x360_shared.section_offset != cache->map.section_offset[2]))
	{
		data = x360_shared.data;
		groups = x360_shared.tag_groups;
		addresses = x360_shared.tag_addresses;
		memset(&x360_shared, 0, sizeof(x360_shared));
	}
	pthread_mutex_unlock(&x360_shared_lock);
	free(data);
	free(groups);
	free(addresses);
}

/* (h3_cache.h) a parked translation freed now, for a caller that knows the
map is not read again soon (a console's level a few seconds into its game,
its first frames' reads done): a cache of the map opened later makes it
again */
H3_ALIGN long h3_cache_translation_unpark(void)
{
	unsigned char *data = NULL;
	unsigned long *groups = NULL, *addresses = NULL;
	long kb = 0;

	pthread_mutex_lock(&x360_shared_lock);
	if (x360_shared.data && x360_shared.references > 0)
		kb = -1;
	else if (x360_shared.data)
	{
		kb = (long)(x360_shared.size / 1024);
		data = x360_shared.data;
		groups = x360_shared.tag_groups;
		addresses = x360_shared.tag_addresses;
		memset(&x360_shared, 0, sizeof(x360_shared));
	}
	pthread_mutex_unlock(&x360_shared_lock);
	free(data);
	free(groups);
	free(addresses);
	return kb;
}

/* an Xbox 360 map's names, string ids and tags (h3_x360.h): its tag section
read whole and rebuilt in MCC's layout; FALSE and why if not */
H3_ALIGN static boolean open_x360(struct h3_cache *cache, unsigned char const *header, char *why, long why_size)
{
	unsigned long debug_mask = cache->map.masks[0];
	unsigned char *tags;
	boolean translated;
	long i;

	cache->x360 = TRUE;
	cache->x360_odst = h3x_header_is_odst(header, H3X_HEADER_SIZE);
	memcpy(cache->name, header + 0x18C, 31);
	memcpy(cache->scenario, header + 0x1B0, sizeof(cache->scenario) - 1);
	cache->virtual_base = 0;
	if (!x360_shared_take(cache))
	{
		x360_shared_drop_other(cache);
		if (cache->map.section_size[2] > 0x10000000UL || !(tags = malloc(cache->map.section_size[2] + 16)))
		{
			why_set(why, why_size, "out of memory for its tags");
			return FALSE;
		}
		if (!file_read_at(cache->map.file, cache->map.section_offset[2], tags, cache->map.section_size[2]))
		{
			free(tags);
			why_set(why, why_size, "its tag section cannot be read");
			return FALSE;
		}
		translated = h3x_translate(tags, cache->map.section_size[2], be32(header + 0x2E8), be32(header + 0x10), cache->x360_odst, &cache->x,
			why, why_size);
		free(tags);
		if (!translated)
			return FALSE;
		x360_shared_offer(cache, cache->map.section_size[2], cache->map.section_offset[2]);
	}
	cache->tag_count = cache->x.tag_count;
	cache->tag_groups = cache->x.tag_groups;
	cache->tag_addresses = cache->x.tag_addresses;
	cache->x.tag_groups = NULL;
	cache->x.tag_addresses = NULL;
	tags_table_x360(cache, header);
	/* (the tag section's bounds are the translation's from here) */
	cache->map.section_size[2] = cache->x.size;
	cache->section = cache->x.data;

	/* the names (count, data, size, offsets at 0x2B4) */
	{
		long count = (long)be32(header + 0x2B4);
		unsigned long data = (be32(header + 0x2B8) + debug_mask) & 0xFFFFFFFFUL;
		unsigned long size = be32(header + 0x2BC);
		unsigned long offsets = (be32(header + 0x2C0) + debug_mask) & 0xFFFFFFFFUL;

		if (count < 0 || count > H3_MAXIMUM_TAGS || size > H3_MAXIMUM_NAME_BYTES ||
			!(cache->names = malloc(size + 1)) || !(cache->name_offsets = malloc((cache->tag_count + count + 1) * sizeof(long))) ||
			!file_read_at(cache->map.file, data, cache->names, size) ||
			!file_read_at(cache->map.file, offsets, cache->name_offsets, 4 * count))
		{
			why_set(why, why_size, "its tag names are damaged");
			return FALSE;
		}
		cache->names[size] = 0;
		cache->names_size = size;
		for (i = 0; i < count; i++)
		{
			long o = (long)be32((unsigned char const *)&cache->name_offsets[i]);

			cache->name_offsets[i] = o < 0 || (unsigned long)o >= size ? -1 : o;
		}
		for (i = count; i < cache->tag_count; i++)
			cache->name_offsets[i] = -1;
	}

	/* the string ids (count, data size, offsets' and data's offsets at 0x158) */
	{
		long count = (long)be32(header + 0x158);
		unsigned long size = be32(header + 0x15C);
		unsigned long offsets = (be32(header + 0x160) + debug_mask) & 0xFFFFFFFFUL;
		unsigned long data = (be32(header + 0x164) + debug_mask) & 0xFFFFFFFFUL;

		if (count < 0 || count > H3_MAXIMUM_STRINGS || size > H3_MAXIMUM_NAME_BYTES ||
			!(cache->strings = malloc(size + 1)) || !(cache->string_offsets = malloc((count + 1) * sizeof(long))) ||
			!file_read_at(cache->map.file, data, cache->strings, size) ||
			!file_read_at(cache->map.file, offsets, cache->string_offsets, 4 * count))
		{
			why_set(why, why_size, "its string ids are damaged");
			return FALSE;
		}
		cache->strings[size] = 0;
		cache->strings_size = size;
		cache->string_count = count;
		for (i = 0; i < count; i++)
		{
			long o = (long)be32((unsigned char const *)&cache->string_offsets[i]);

			cache->string_offsets[i] = o < 0 || (unsigned long)o >= size ? -1 : o;
		}
	}
	platform_log("h3 cache: %s: an Xbox 360 map (version 11): %ld tags (%ld of them its lightmap BSPs), %ld with no table; "
		"its tags %lu KB in MCC's layout", cache->name, cache->tag_count, cache->tag_count - cache->x.map_tag_count,
		cache->x.untranslated, cache->x.size / 1024);
	return TRUE;
}

/* (h3_tags.h) whether the tag reads are served from the section in place:
HALO_H3_MAPPED_TAGS=0 reads MCC's through the blocks instead, as before (the
same bytes: to compare the two) */
H3_ALIGN static boolean in_place_wanted(void)
{
	char const *setting = getenv("HALO_H3_MAPPED_TAGS");

	return !(setting && setting[0] && !atoi(setting));
}

/* (an MCC map) its tag section mapped in place from the file at path */
H3_ALIGN static void section_map(struct h3_cache *cache, char const *path)
{
	if (!native_file_mapping_available() ||
		!native_file_map_open(&cache->section_map, path, cache->map.section_offset[2], cache->map.section_size[2], TRUE))
	{
		return;
	}
	if (!cache->section_map.mapped)
	{
		/* (no mapping here: the blocks, as before, rather than a second copy) */
		native_file_map_close(&cache->section_map);
		return;
	}
	cache->section = cache->section_map.data;
	cache->in_place = in_place_wanted();
	if (getenv("HALO_H3_DEBUG"))
		platform_log("h3 cache: %s: its tag section mapped in place (%lu KB)%s", cache->name, cache->map.section_size[2] / 1024,
			cache->in_place ? "" : ", read through the blocks (HALO_H3_MAPPED_TAGS=0)");
}

/* (h3_cache_open, an MCC map, its index read) the tag table over the
section in place: each tag's groups (the group table's three tags: its
own, its parent's, its parent's parent), salt and definition. Halo 3's
engine reads its tags the same way (Aaron Summers' Halo 3 decomp, commit
f0728e3, tu/blamlibxbox/cache_files.cpp: tag_instance_try_and_get,
tag_try_and_get_unsafe; include/tag_files/tag_types.h: cache_file_tag_instance
and cache_file_tag_group) */
H3_ALIGN static void tags_table_mcc(struct h3_cache *cache, long group_count, unsigned long groups, unsigned long instances)
{
	struct native_tag_pointer_rule rule;
	long i;

	if (!cache->section)
		return;
	rule.virtual_base = cache->virtual_base - cache->map.pointer_bias;
	rule.shift = 2;
	if (!native_tags_begin(&cache->tags, cache->section, cache->map.section_size[2], &rule, cache->tag_count))
		return;
	for (i = 0; i < cache->tag_count; i++)
	{
		struct native_tag_instance *instance = &cache->tags.instances[i];
		unsigned char const *t = native_tag_bytes(&cache->tags, instances + 8 * (unsigned long)i, 8);
		unsigned char const *g;
		unsigned short group;

		if (!t)
			goto failed;
		group = (unsigned short)(t[0] | (t[1] << 8));
		instance->salt = (unsigned short)(t[2] | (t[3] << 8));
		if (group == 0xFFFF || (long)group >= group_count || !(g = native_tag_bytes(&cache->tags, groups + 16 * (unsigned long)group, 16)))
			continue;
		instance->group_index = group;
		instance->group_tags[0] = le32(g);
		instance->group_tags[1] = le32(g + 4);
		instance->group_tags[2] = le32(g + 8);
		instance->offset = cache->tag_addresses[i] ? cache->tag_addresses[i] : NATIVE_TAG_NO_OFFSET;
	}
	cache->tags_ready = TRUE;
	return;

failed:
	native_tags_end(&cache->tags);
}

/* (open_x360, the section translated) the tag table over the translation:
the groups and salts from the 360 file's own index (big-endian: the
group table 16 bytes a group, the tags 8 a tag), the definitions where the
translation put them; the lightmap BSPs made from the sLdT tags (past the
map's own tags) of the group 'Lbsp' alone, salt 0 as the translation's
references to them name them */
H3_ALIGN static void tags_table_x360(struct h3_cache *cache, unsigned char const *header)
{
	unsigned long base = be32(header + 0x2E8), index = be32(header + 0x10);
	unsigned long size = cache->map.section_size[2], offset = cache->map.section_offset[2];
	unsigned char head[16], *groups = NULL, *instances = NULL;
	long group_count, count, i;
	unsigned long groups_at, instances_at;
	struct native_tag_pointer_rule rule;

	rule.virtual_base = 0;
	rule.shift = 2;
	if (!cache->x.data || index < base || index - base > size - 16 ||
		!file_read_at(cache->map.file, offset + (index - base), head, 16))
	{
		return;
	}
	group_count = (long)be32(head);
	count = (long)be32(head + 8);
	groups_at = be32(head + 4) - base;
	instances_at = be32(head + 0xC) - base;
	if (group_count <= 0 || group_count > 0x400 || count != cache->x.map_tag_count || be32(head + 4) < base || be32(head + 0xC) < base ||
		groups_at > size || 16UL * (unsigned long)group_count > size - groups_at ||
		instances_at > size || 8UL * (unsigned long)count > size - instances_at)
	{
		return;
	}
	groups = malloc(16UL * (unsigned long)group_count);
	instances = malloc(8UL * (unsigned long)count);
	if (!groups || !instances || !file_read_at(cache->map.file, offset + groups_at, groups, 16UL * (unsigned long)group_count) ||
		!file_read_at(cache->map.file, offset + instances_at, instances, 8UL * (unsigned long)count) ||
		!native_tags_begin(&cache->tags, cache->x.data, cache->x.size, &rule, cache->tag_count))
	{
		free(groups);
		free(instances);
		return;
	}
	for (i = 0; i < cache->tag_count; i++)
	{
		struct native_tag_instance *instance = &cache->tags.instances[i];

		if (i < count)
		{
			unsigned char const *t = instances + 8 * i;
			unsigned short group = (unsigned short)((t[0] << 8) | t[1]);

			instance->salt = (unsigned short)((t[2] << 8) | t[3]);
			if (group == 0xFFFF || (long)group >= group_count)
				continue;
			instance->group_index = group;
			instance->group_tags[0] = be32(groups + 16 * group);
			instance->group_tags[1] = be32(groups + 16 * group + 4);
			instance->group_tags[2] = be32(groups + 16 * group + 8);
		}
		else
		{
			instance->salt = 0;
			instance->group_tags[0] = cache->tag_groups[i];
		}
		instance->offset = cache->tag_addresses[i] ? cache->tag_addresses[i] : NATIVE_TAG_NO_OFFSET;
	}
	free(groups);
	free(instances);
	cache->tags_ready = TRUE;
}

/* ---------- public code */

H3_ALIGN boolean h3_cache_is_reach(struct h3_cache const *cache)
{
	return cache && cache->map.reach;
}

H3_ALIGN boolean h3_cache_file_is_halo3(char const *path)
{
	unsigned char *header = malloc(H3_CACHE_HEADER_SIZE);
	struct h3_file f;
	boolean result;

	if (!header)
		return FALSE;
	result = file_open(&f, path, header);
	if (result)
		file_close(&f);
	free(header);

	return result;
}

H3_ALIGN struct h3_cache *h3_cache_open(char const *maps_directory, char const *name, char *why, long why_size)
{
	struct h3_cache *cache = calloc(1, sizeof(*cache));
	unsigned char *header = malloc(H3_CACHE_HEADER_SIZE);
	char path[H3_CACHE_NAME_SIZE + 64];
	unsigned long index, debug_mask;
	long group_count, i;
	unsigned long long groups_va, tags_va;
	unsigned char const *ih;
	unsigned long *group_tags = NULL;

	if (!cache || !header)
	{
		why_set(why, why_size, "out of memory");
		goto failed;
	}
	snprintf(cache->directory, sizeof(cache->directory), "%s", maps_directory);
	snprintf(path, sizeof(path), "%s%s.map", maps_directory, name);
	if (!file_open(&cache->map, path, header))
	{
		why_set(why, why_size, "it is not a Halo 3 map this engine reads (MCC's, version 13, or the Xbox 360's, version 11)");
		goto failed;
	}
	if (cache->map.x360)
	{
		cache->signature_hash = h3_cache_signature_crc(header + H3_CACHE_X360_SIGNATURE, H3_CACHE_X360_SIGNATURE_SIZE);
		if (!open_x360(cache, header, why, why_size))
			goto failed;
		goto resources;
	}
	memcpy(cache->name, header + 0xC0, 31);
	memcpy(cache->scenario, header + 0xE0, sizeof(cache->scenario) - 1);
	cache->virtual_base = le64(header + 0x2E0);
	section_map(cache, path);
	index = (unsigned long)(le64(header + 0x2E8) - cache->virtual_base);
	debug_mask = cache->map.masks[0];

	/* the index, the groups and the tags */
	ih = h3_cache_at(cache, index, 0x20);
	if (!ih)
	{
		why_set(why, why_size, "its tag index is damaged");
		goto failed;
	}
	group_count = (long)le32(ih);
	groups_va = le64(ih + 8);
	cache->tag_count = (long)le32(ih + 0x10);
	tags_va = le64(ih + 0x18);
	if (group_count <= 0 || group_count > 0x400 || cache->tag_count <= 0 || cache->tag_count > H3_MAXIMUM_TAGS ||
		groups_va < cache->virtual_base || tags_va < cache->virtual_base)
	{
		why_set(why, why_size, "its tag index is damaged");
		goto failed;
	}
	group_tags = malloc(group_count * sizeof(unsigned long));
	cache->tag_groups = calloc(cache->tag_count, sizeof(unsigned long));
	cache->tag_addresses = calloc(cache->tag_count, sizeof(unsigned long));
	if (!group_tags || !cache->tag_groups || !cache->tag_addresses)
	{
		why_set(why, why_size, "out of memory");
		goto failed;
	}
	for (i = 0; i < group_count; i++)
	{
		unsigned char const *g = h3_cache_at(cache, (unsigned long)(groups_va - cache->virtual_base) + 16 * i, 16);

		if (!g)
		{
			why_set(why, why_size, "its tag groups are damaged");
			goto failed;
		}
		group_tags[i] = le32(g);
	}
	for (i = 0; i < cache->tag_count; i++)
	{
		unsigned char const *t = h3_cache_at(cache, (unsigned long)(tags_va - cache->virtual_base) + 8 * i, 8);
		short group;

		if (!t)
		{
			why_set(why, why_size, "its tags are damaged");
			goto failed;
		}
		group = (short)(t[0] | (t[1] << 8));
		cache->tag_groups[i] = group >= 0 && group < group_count ? group_tags[group] : 0;
		cache->tag_addresses[i] = group >= 0 ? address_of_pointer(cache, le32(t + 4)) : 0xFFFFFFFFUL;
		if (cache->tag_addresses[i] == 0xFFFFFFFFUL)
			cache->tag_addresses[i] = 0;
	}
	tags_table_mcc(cache, group_count, (unsigned long)(groups_va - cache->virtual_base), (unsigned long)(tags_va - cache->virtual_base));

	/* the names */
	{
		long count = (long)le32(header + 0x20);
		unsigned long data = (le32(header + 0x24) + debug_mask) & 0xFFFFFFFFUL;
		unsigned long size = le32(header + 0x28);
		unsigned long offsets = (le32(header + 0x2C) + debug_mask) & 0xFFFFFFFFUL;

		if (count < 0 || count > H3_MAXIMUM_TAGS || size > H3_MAXIMUM_NAME_BYTES ||
			!(cache->names = malloc(size + 1)) || !(cache->name_offsets = malloc((count + 1) * sizeof(long))) ||
			!file_read_at(cache->map.file, data, cache->names, size) ||
			!file_read_at(cache->map.file, offsets, cache->name_offsets, 4 * count))
		{
			why_set(why, why_size, "its tag names are damaged");
			goto failed;
		}
		cache->names[size] = 0;
		cache->names_size = size;
		for (i = 0; i < count; i++)
		{
			if (cache->name_offsets[i] < 0 || (unsigned long)cache->name_offsets[i] >= size)
				cache->name_offsets[i] = -1;
		}
		if (count < cache->tag_count)
		{
			long *grown = realloc(cache->name_offsets, cache->tag_count * sizeof(long));

			if (!grown)
				goto failed;
			cache->name_offsets = grown;
			for (i = count; i < cache->tag_count; i++)
				cache->name_offsets[i] = -1;
		}
	}

	/* the string ids */
	{
		long count = (long)le32(header + 0x30);
		unsigned long data = (le32(header + 0x34) + debug_mask) & 0xFFFFFFFFUL;
		unsigned long size = le32(header + 0x38);
		unsigned long offsets = (le32(header + 0x3C) + debug_mask) & 0xFFFFFFFFUL;
		if (count < 0 || count > H3_MAXIMUM_STRINGS || size > H3_MAXIMUM_NAME_BYTES ||
			!(cache->strings = malloc(size + 1)) || !(cache->string_offsets = malloc((count + 1) * sizeof(long))) ||
			!file_read_at(cache->map.file, data, cache->strings, size) ||
			!file_read_at(cache->map.file, offsets, cache->string_offsets, 4 * count))
		{
			why_set(why, why_size, "its string ids are damaged");
			goto failed;
		}
		cache->strings[size] = 0;
		cache->strings_size = size;
		cache->string_count = count;
		{
			long set_count = (long)le32(header + 0x40);
			unsigned long sets = (le32(header + 0x44) + debug_mask) & 0xFFFFFFFFUL;
			unsigned char raw[4 * H3_STRING_SET_ROOM];

			if (set_count < 1 || set_count > (cache->map.reach ? H3_STRING_SET_ROOM : H3_STRING_SET_MAXIMUM) || !file_read_at(cache->map.file, sets, raw, 4 * (unsigned long)set_count))
			{
				why_set(why, why_size, "its string ids are damaged");
				goto failed;
			}
			cache->string_set_count = set_count;
			for (i = 0; i < set_count; i++)
				cache->string_sets[i] = le32(raw + 4 * i);
		}
		for (i = 0; i < count; i++)
		{
			if (cache->string_offsets[i] < 0 || (unsigned long)cache->string_offsets[i] >= size)
				cache->string_offsets[i] = -1;
		}
	}

	/* the resources: zone and play */
resources:
	{
		long zone = h3_cache_find_tag(cache, 'zone', NULL);
		long play = h3_cache_find_tag(cache, 'play', NULL);
		long shared_count;
		unsigned long shared;
		unsigned long layout;

		/* (the play tag's layout; with no play tag's data, a map built
		with the Editing Kit's, the zone's own at 0x1C - its pages' offsets
		the file's) */
		cache->pages_in_file = play == NONE;
		layout = play != NONE ? cache->tag_addresses[play] : zone != NONE ? cache->tag_addresses[zone] + 0x1C : 0;
		if (zone == NONE || !layout ||
			!h3_cache_block(cache, cache->tag_addresses[zone] + 0x64, H3_ZONE_RESOURCE_SIZE, &cache->resource_count,
				&cache->resources) ||
			!h3_cache_block(cache, layout + 0x18, H3_PLAY_PAGE_SIZE, &cache->page_count, &cache->pages) ||
			!h3_cache_block(cache, layout + 0x3C, H3_PLAY_LOCATION_SIZE, &cache->location_count, &cache->locations) ||
			!h3_cache_block(cache, layout + 0x0C, H3_PLAY_SHARED_SIZE, &shared_count, &shared) ||
			!h3_cache_block(cache, layout + 0x24, 0x10, &cache->size_count, &cache->sizes))
		{
			why_set(why, why_size, "its resources are damaged");
			goto failed;
		}
		cache->info_size = h3_cache_read32(cache, cache->tag_addresses[zone] + 0x148);
		cache->info_address = address_of_pointer(cache, h3_cache_read32(cache, cache->tag_addresses[zone] + 0x154));
		if (cache->info_address == 0xFFFFFFFFUL || cache->info_size > cache->map.section_size[2] - cache->info_address)
		{
			why_set(why, why_size, "its resources are damaged");
			goto failed;
		}
		cache->shared_count = shared_count < H3_MAXIMUM_SHARED ? shared_count : H3_MAXIMUM_SHARED;
		for (i = 0; i < cache->shared_count; i++)
		{
			char const *p = h3_cache_at(cache, shared + H3_PLAY_SHARED_SIZE * i, 0x100);
			char text[0x101];
			char const *base;

			if (!p)
				continue;
			memcpy(text, p, 0x100);
			text[0x100] = 0;
			/* (the last of either separator: a name alone, never a way out of
			the folder - the file's own text) */
			base = strrchr(text, '\\');
			if (strrchr(text, '/') > base)
				base = strrchr(text, '/');
			base = base ? base + 1 : text;
			if (strstr(base, ".."))
				base = "";
			snprintf(cache->shared_names[i], sizeof(cache->shared_names[i]), "%s", base);
		}
	}
	/* (the resource types' names: the zone's first block, a string id at 0x18) */
	{
		long zone = h3_cache_find_tag(cache, 'zone', NULL), count;
		unsigned long types;

		if (zone != NONE && h3_cache_block(cache, cache->tag_addresses[zone] + 4, 0x1C, &count, &types))
		{
			for (i = 0; i < count && i < 16; i++)
			{
				snprintf(cache->resource_types[i], sizeof(cache->resource_types[i]), "%s",
					h3_cache_string(cache, h3_cache_read32(cache, types + 0x1C * i + 0x18)));
			}
			cache->resource_type_count = count < 16 ? count : 16;
		}
	}
	/* (the table's names: the cache's own) */
	if (cache->tags_ready)
	{
		cache->tags.names = cache->names;
		cache->tags.names_size = cache->names_size;
		cache->tags.name_offsets = cache->name_offsets;
		cache->tags.name_count = cache->name_offsets ? cache->tag_count : 0;
	}
	free(group_tags);
	free(header);
	/* (a selected map variant of this map: its objects over the scenario's, for every reader of this cache) */
	h3_map_variant_cache_opened(cache, maps_directory);

	return cache;

failed:
	free(group_tags);
	free(header);
	if (cache)
		h3_cache_close(cache);
	return NULL;
}

H3_ALIGN void h3_cache_close(struct h3_cache *cache)
{
	long i;

	if (!cache)
		return;
	kept_let_go_all(cache);
	native_tags_end(&cache->tags);
	native_file_map_close(&cache->section_map);
	file_close(&cache->map);
	for (i = 0; i < H3_MAXIMUM_SHARED; i++)
		file_close(&cache->shared[i]);
	for (i = 0; i < H3_BLOCK_SLOTS; i++)
		free(cache->blocks[i].data);
	for (i = 0; i < H3_SCRATCH_SLOTS; i++)
		free(cache->scratch[i]);
	free(cache->tag_groups);
	free(cache->tag_addresses);
	x360_shared_release(cache);
	h3x_section_free(&cache->x);
	free(cache->names);
	free(cache->name_offsets);
	free(cache->strings);
	free(cache->string_offsets);
	free(cache->locale_ids);
	free(cache->locale_offsets);
	free(cache->locale_data);
	for (i = 0; i < cache->overlay_count; i++)
		free(cache->overlays[i].data);
	for (i = 0; i < cache->access_count; i++)
	{
		long k;

		for (k = 0; k < cache->access[i].count; k++)
			free(cache->access[i].points[k].window);
		free(cache->access[i].points);
	}
	free(cache->access);
	free(cache);
}

H3_ALIGN void h3_cache_trim(struct h3_cache *cache)
{
	long i;

	if (!cache)
		return;
	for (i = 0; i < H3_BLOCK_SLOTS; i++)
	{
		free(cache->blocks[i].data);
		cache->blocks[i].data = NULL;
		cache->blocks[i].index = 0;
	}
	for (i = 0; i < H3_SCRATCH_SLOTS; i++)
	{
		free(cache->scratch[i]);
		cache->scratch[i] = NULL;
		cache->scratch_size[i] = 0;
	}
	native_file_map_release(&cache->section_map);
	kept_let_go_all(cache);
}

H3_ALIGN boolean h3_cache_is_x360(struct h3_cache const *cache)
{
	return cache && cache->x360;
}

H3_ALIGN boolean h3_cache_map_signature_hash(struct h3_cache const *cache, unsigned long *hash)
{
	if (!cache || !cache->x360)
		return FALSE;
	if (hash)
		*hash = cache->signature_hash;
	return TRUE;
}

H3_ALIGN boolean h3_cache_translation_shared(struct h3_cache const *cache, struct h3_cache const *other)
{
	return cache && other && cache->x360 && other->x360 && cache->x_shared && other->x_shared && cache->x.data == other->x.data;
}

H3_ALIGN char const *h3_cache_name(struct h3_cache const *cache)
{
	return cache->name;
}

H3_ALIGN char const *h3_cache_scenario_path(struct h3_cache const *cache)
{
	return cache->scenario;
}

H3_ALIGN long h3_cache_tag_count(struct h3_cache const *cache)
{
	return cache->tag_count;
}

H3_ALIGN boolean h3_cache_tag_get(struct h3_cache const *cache, long index, struct h3_cache_tag *tag)
{
	record_note(cache, H3_CACHE_NOTE_TAG, (unsigned long)index, 0);
	if (index < 0 || index >= cache->tag_count || !cache->tag_addresses[index])
		return FALSE;
	tag->group_tag = cache->tag_groups[index];
	tag->address = cache->tag_addresses[index];
	return TRUE;
}

H3_ALIGN char const *h3_cache_tag_name(struct h3_cache const *cache, long index)
{
	record_note(cache, H3_CACHE_NOTE_NAME, (unsigned long)index, 0);
	if (index < 0 || index >= cache->tag_count || !cache->name_offsets || cache->name_offsets[index] < 0)
		return "";
	return cache->names + cache->name_offsets[index];
}

H3_ALIGN long h3_cache_find_tag(struct h3_cache const *cache, unsigned long group_tag, char const *name)
{
	long i;

	for (i = 0; i < cache->tag_count; i++)
	{
		if (cache->tag_groups[i] == group_tag && cache->tag_addresses[i] &&
			(!name || (cache->name_offsets && cache->name_offsets[i] >= 0 && !strcmp(cache->names + cache->name_offsets[i], name))))
		{
			/* (a recording notes the tag found, not every name passed) */
			record_note(cache, H3_CACHE_NOTE_NAME, (unsigned long)i, 0);
			record_note(cache, H3_CACHE_NOTE_TAG, (unsigned long)i, 0);
			return i;
		}
	}
	return NONE;
}

H3_ALIGN long h3_cache_tag_from_datum(struct h3_cache const *cache, unsigned long datum)
{
	long index = (long)(datum & 0xFFFF);

	record_note(cache, H3_CACHE_NOTE_TAG, (unsigned long)index, 0);
	if (datum == 0xFFFFFFFFUL || index >= cache->tag_count || !cache->tag_addresses[index])
		return NONE;
	return index;
}

H3_ALIGN boolean h3_cache_overlay_block(struct h3_cache *cache, unsigned long address, unsigned long element_size, long count,
	void const *data)
{
	struct h3_overlay *overlay;
	unsigned long size = (unsigned long)count * element_size;
	long i;

	if (count < 0 || count > 0x10000 || element_size < 1 || element_size > 0x1000)
		return FALSE;
	for (i = 0; i < cache->overlay_count && cache->overlays[i].address != address; i++)
		;
	if (i >= H3_OVERLAY_MAXIMUM || cache->overlay_next > 0x0FFFFFFFUL - size)
		return FALSE;
	overlay = &cache->overlays[i];
	if (i < cache->overlay_count)
		free(overlay->data);
	overlay->data = malloc(size ? size : 1);
	if (!overlay->data)
	{
		/* (the block as the map has it again) */
		overlay->address = 0xFFFFFFFFUL;
		overlay->count = 0;
		overlay->size = 0;
		if (i == cache->overlay_count)
			cache->overlay_count++;
		return FALSE;
	}
	if (size)
		memcpy(overlay->data, data, size);
	overlay->address = address;
	overlay->count = count;
	overlay->size = size;
	overlay->base = H3_OVERLAY_BASE + cache->overlay_next;
	/* (each one's bytes at addresses of its own, a multiple of 16 on) */
	cache->overlay_next += (size + 0x1F) & ~0xFUL;
	if (i == cache->overlay_count)
		cache->overlay_count++;
	return TRUE;
}

H3_ALIGN boolean h3_cache_read(struct h3_cache *cache, unsigned long address, unsigned long size, void *out)
{
	unsigned char *o = out;

	if (address >= H3_OVERLAY_BASE)
	{
		long i;

		for (i = 0; i < cache->overlay_count; i++)
		{
			struct h3_overlay const *overlay = &cache->overlays[i];

			if (overlay->data && address >= overlay->base && address - overlay->base <= overlay->size &&
				size <= overlay->size - (address - overlay->base))
			{
				memcpy(o, overlay->data + (address - overlay->base), size);
				return TRUE;
			}
		}
		return FALSE;
	}
	record_note(cache, H3_CACHE_NOTE_RANGE, address, size);
	if (address > cache->map.section_size[2] || size > cache->map.section_size[2] - address)
		return FALSE;
	if (cache->x360)
	{
		memcpy(o, cache->x.data + address, size);
		return TRUE;
	}
	if (cache->in_place)
	{
		memcpy(o, cache->section + address, size);
		return TRUE;
	}
	while (size)
	{
		unsigned long block = address / H3_BLOCK_SIZE, within = address % H3_BLOCK_SIZE;
		unsigned long n = H3_BLOCK_SIZE - within;
		unsigned char const *data = block_get(cache, block);

		if (!data)
			return FALSE;
		if (n > size)
			n = size;
		memcpy(o, data + within, n);
		o += n;
		address += n;
		size -= n;
	}
	return TRUE;
}

H3_ALIGN void const *h3_cache_at(struct h3_cache *cache, unsigned long address, unsigned long size)
{
	long slot = cache->scratch_next;

	if (size > H3_CACHE_AT_MAXIMUM)
		return NULL;
	/* (the section in place: the bytes where they lie, good until the
	cache is closed) */
	if (cache->in_place || cache->x360)
	{
		if (!cache->section || address > cache->map.section_size[2] || size > cache->map.section_size[2] - address)
			return NULL;
		return cache->section + address;
	}
	if (cache->scratch_size[slot] < size || !cache->scratch[slot])
	{
		unsigned long want = size < 256 ? 256 : size;
		unsigned char *grown = realloc(cache->scratch[slot], want);

		if (!grown)
			return NULL;
		cache->scratch[slot] = grown;
		cache->scratch_size[slot] = want;
	}
	if (!h3_cache_read(cache, address, size, cache->scratch[slot]))
		return NULL;
	cache->scratch_next = (slot + 1) % H3_SCRATCH_SLOTS;

	return cache->scratch[slot];
}

H3_ALIGN unsigned long h3_cache_read32(struct h3_cache *cache, unsigned long address)
{
	unsigned char b[4];

	if ((cache->in_place || cache->x360) && cache->section && address <= cache->map.section_size[2] &&
		cache->map.section_size[2] - address >= 4)
	{
		return le32(cache->section + address);
	}

	return h3_cache_read(cache, address, 4, b) ? le32(b) : 0;
}

H3_ALIGN short h3_cache_read16(struct h3_cache *cache, unsigned long address)
{
	unsigned char b[2];

	return h3_cache_read(cache, address, 2, b) ? (short)(b[0] | (b[1] << 8)) : 0;
}

H3_ALIGN float h3_cache_readf(struct h3_cache *cache, unsigned long address)
{
	unsigned long v = h3_cache_read32(cache, address);
	float f;

	memcpy(&f, &v, 4);
	return f;
}

/* a tag data reference at address (its size at 0, its pointer at 0xC): the
size and the bytes' address; FALSE if they are not in the map */
H3_ALIGN boolean h3_cache_data(struct h3_cache *cache, unsigned long address, unsigned long *size, unsigned long *bytes)
{
	unsigned char b[0x10];
	unsigned long at;

	*size = 0;
	*bytes = 0;
	if (!h3_cache_read(cache, address, sizeof(b), b))
		return FALSE;
	if (le32(b) == 0)
		return TRUE;
	at = address_of_pointer(cache, le32(b + 0xC));
	if (at == 0xFFFFFFFFUL || le32(b) > 0x1000000 || le32(b) > cache->map.section_size[2] - at)
		return FALSE;
	*size = le32(b);
	*bytes = at;
	return TRUE;
}

H3_ALIGN boolean h3_cache_block(struct h3_cache *cache, unsigned long address, unsigned long element_size, long *count,
	unsigned long *elements)
{
	unsigned char b[8];
	long n;
	unsigned long at;

	*count = 0;
	*elements = 0;
	/* (a block given other elements: h3_cache_overlay_block) */
	for (n = 0; n < cache->overlay_count; n++)
	{
		struct h3_overlay const *overlay = &cache->overlays[n];

		if (overlay->address == address && overlay->data)
		{
			if ((unsigned long long)overlay->count * element_size > overlay->size)
				return FALSE;
			*count = overlay->count;
			*elements = overlay->count ? overlay->base : 0;
			return TRUE;
		}
	}
	if (!h3_cache_read(cache, address, 8, b))
		return FALSE;
	n = (long)le32(b);
	if (n == 0)
		return TRUE;
	at = address_of_pointer(cache, le32(b + 4));
	if (n < 0 || n > 0x1000000 || at == 0xFFFFFFFFUL ||
		(unsigned long long)n * element_size > cache->map.section_size[2] - at)
	{
		return FALSE;
	}
	*count = n;
	*elements = at;
	return TRUE;
}

H3_ALIGN long h3_cache_reference(struct h3_cache *cache, unsigned long address)
{
	return h3_cache_tag_from_datum(cache, h3_cache_read32(cache, address + 0xC));
}

/* (the globals' player representations: Halo 3's s_game_globals
player_representations, 0x54 an element at 0x164 on the 360 - the
first-person hands, body and third-person unit, its variant, two sounds.
MCC's keep them at 0x440, 0x5C an element, eight bytes first - a name and
its flags - and the hands' reference at 8. On every stock MCC
multiplayer map the Spartan's (2) and the Elite's (3) are mp_masterchief's
and mp_elite's fp: the arms the weapons were made with by name) */
#define H3_GLOBALS_PLAYER_REPRESENTATIONS 0x440UL
#define H3_PLAYER_REPRESENTATION_SIZE 0x5CUL
#define H3_PLAYER_REPRESENTATION_HANDS 0x8UL

/* Halo 3 attaches a player's first-person weapon to the hands of its
character's representation (first_person_weapon_attach:
game_globals->player_representations[character].first_person_hands; a
multiplayer Spartan is 2, an Elite 3 - game_get_player_character_type) */
H3_ALIGN long h3_cache_player_hands(struct h3_cache *cache, long representation)
{
	long tag = cache && !cache->x360 ? h3_cache_find_tag(cache, 'matg', NULL) : NONE, count, hands;
	struct h3_cache_tag t;
	unsigned long elements;

	if (representation < 0 || tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !t.address ||
		!h3_cache_block(cache, t.address + H3_GLOBALS_PLAYER_REPRESENTATIONS, H3_PLAYER_REPRESENTATION_SIZE, &count, &elements) ||
		representation >= count)
	{
		return NONE;
	}
	hands = h3_cache_reference(cache, elements + H3_PLAYER_REPRESENTATION_SIZE * (unsigned long)representation +
		H3_PLAYER_REPRESENTATION_HANDS);
	return hands != NONE && h3_cache_tag_get(cache, hands, &t) && t.group_tag == 'mode' && t.address ? hands : NONE;
}

/* the English strings: the globals' (matg) English table in MCC's layout
(the 360's the same once translated) - the number of strings at 0x18, their
data's size at 0x1C, the index's and the data's offsets in the localization
section at 0x20 and 0x24; the index eight bytes a string (its string id, its
text's offset in the data), the data UTF-8 */
H3_ALIGN static void locale_read(struct h3_cache *cache)
{
	long tag = h3_cache_find_tag(cache, 'matg', NULL), i;
	struct h3_cache_tag matg;
	unsigned char table[16], *index = NULL;
	unsigned long count, size, index_offset, data_offset;

	cache->locale_tried = TRUE;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &matg) || !matg.address || !h3_cache_read(cache, matg.address + 0x18, 16, table))
		return;
	count = le32(table);
	size = le32(table + 4);
	index_offset = (le32(table + 8) + cache->map.masks[3]) & 0xFFFFFFFFUL;
	data_offset = (le32(table + 12) + cache->map.masks[3]) & 0xFFFFFFFFUL;
	if (count < 1 || count > 65536 || size < 1 || size > (8UL << 20) || index_offset > cache->map.file_size ||
		count * 8 > cache->map.file_size - index_offset || data_offset > cache->map.file_size || size > cache->map.file_size - data_offset)
	{
		return;
	}
	index = malloc(count * 8);
	cache->locale_ids = malloc(count * sizeof(unsigned long));
	cache->locale_offsets = malloc(count * sizeof(unsigned long));
	cache->locale_data = malloc(size + 1);
	if (!index || !cache->locale_ids || !cache->locale_offsets || !cache->locale_data ||
		!file_read_at(cache->map.file, index_offset, index, count * 8) ||
		!file_read_at(cache->map.file, data_offset, cache->locale_data, size))
	{
		free(index);
		free(cache->locale_ids);
		free(cache->locale_offsets);
		free(cache->locale_data);
		cache->locale_ids = cache->locale_offsets = NULL;
		cache->locale_data = NULL;
		return;
	}
	cache->locale_data[size] = 0;
	cache->locale_size = size;
	for (i = 0; i < (long)count; i++)
	{
		cache->locale_ids[i] = cache->x360 ? be32(index + 8 * i) : le32(index + 8 * i);
		cache->locale_offsets[i] = cache->x360 ? be32(index + 8 * i + 4) : le32(index + 8 * i + 4);
	}
	cache->locale_count = (long)count;
	free(index);
}

H3_ALIGN boolean h3_cache_unic_range(struct h3_cache *cache, long tag, long *first, long *count)
{
	struct h3_cache_tag unic;
	unsigned char range[4];

	*first = *count = 0;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &unic) || unic.group_tag != 'unic' || !unic.address)
		return FALSE;
	if (cache->x360)
	{
		/* (the translation leaves a string list's ranges out: read from the
		file's own tag - the header's index address at 0x10 and virtual base
		at 0x2E8, the index's tags at its 0xC, eight bytes a tag with its
		address at 4; big-endian) */
		unsigned char header[4], word[4];
		unsigned long base, index, tags, address;

		if (tag >= cache->x.map_tag_count || !file_read_at(cache->map.file, 0x2E8, header, 4))
			return FALSE;
		base = be32(header);
		if (!file_read_at(cache->map.file, 0x10, header, 4))
			return FALSE;
		index = be32(header) - base;
		if (index > cache->map.section_size[2] - 16 || !file_read_at(cache->map.file, cache->map.section_offset[2] + index + 12, word, 4))
			return FALSE;
		tags = be32(word) - base;
		if (tags > cache->map.section_size[2] || 8 * (unsigned long)tag + 8 > cache->map.section_size[2] - tags ||
			!file_read_at(cache->map.file, cache->map.section_offset[2] + tags + 8 * (unsigned long)tag + 4, word, 4))
		{
			return FALSE;
		}
		address = be32(word) - base;
		if (address > cache->map.section_size[2] - 0x24 || !file_read_at(cache->map.file, cache->map.section_offset[2] + address + 0x20, range, 4))
			return FALSE;
		*first = (long)((unsigned long)range[0] << 8 | range[1]);
		*count = (long)((unsigned long)range[2] << 8 | range[3]);
		return TRUE;
	}
	if (!h3_cache_read(cache, unic.address + 0x20, 4, range))
		return FALSE;
	*first = (long)(range[0] | (unsigned long)range[1] << 8);
	*count = (long)(range[2] | (unsigned long)range[3] << 8);
	return TRUE;
}

H3_ALIGN char const *h3_cache_locale_text(struct h3_cache *cache, unsigned long string_id, long first, long count)
{
	long i, end;

	if (!cache->locale_tried)
		locale_read(cache);
	if (!cache->locale_count || !string_id || string_id == 0xFFFFFFFFUL)
		return NULL;
	if (count <= 0 || first < 0 || first >= cache->locale_count)
		first = 0, count = cache->locale_count;
	end = first + count < cache->locale_count ? first + count : cache->locale_count;
	for (i = first; i < end; i++)
	{
		if (cache->locale_ids[i] == string_id && cache->locale_offsets[i] < cache->locale_size)
			return cache->locale_data + cache->locale_offsets[i];
	}
	return NULL;
}

H3_ALIGN char const *h3_cache_string(struct h3_cache const *cache, unsigned long string_id)
{
	unsigned long raw = string_id & 0x7FFFFUL, set = (string_id >> 19) & 0xFF, first = 0, all = 0;
	long index, i;

	record_note(cache, H3_CACHE_NOTE_STRING, string_id, 0);
	if (cache->x360)
	{
		index = h3x_string_index(cache->x360_odst, string_id);
		if (index < 0 || index >= cache->string_count || cache->string_offsets[index] < 0)
			return "";
		return cache->strings + cache->string_offsets[index];
	}
	for (i = 0; i < cache->string_set_count; i++)
	{
		if ((unsigned long)i < set)
			first += cache->string_sets[i];
		all += cache->string_sets[i];
	}
	if (set >= (unsigned long)cache->string_set_count)
		return "";
	if (set == 0)
		index = (long)(raw < cache->string_sets[0] ? raw : raw - cache->string_sets[0] + all);
	else
		index = (long)(raw + first);
	if (index < 0 || index >= cache->string_count || cache->string_offsets[index] < 0)
		return "";
	return cache->strings + cache->string_offsets[index];
}

H3_ALIGN unsigned long h3_cache_string_id(struct h3_cache const *cache, char const *text)
{
	long index, set;
	unsigned long first = 0, all = 0;

	if (!text || !text[0] || cache->x360 || cache->string_set_count < 1)
		return 0;
	for (index = 0; index < cache->string_count; index++)
		if (cache->string_offsets[index] >= 0 && !strcmp(cache->strings + cache->string_offsets[index], text))
			break;
	if (index >= cache->string_count)
		return 0;
	for (set = 0; set < cache->string_set_count; set++)
		all += cache->string_sets[set];
	/* (h3_cache_string's, undone: set 0's first part, then each set's in turn, then set 0's rest) */
	if ((unsigned long)index < cache->string_sets[0])
		return (unsigned long)index;
	if ((unsigned long)index >= all)
		return (unsigned long)index - all + cache->string_sets[0];
	for (set = 0; set < cache->string_set_count; set++)
	{
		if ((unsigned long)index < first + cache->string_sets[set])
			return set == 0 ? (unsigned long)index : ((unsigned long)set << 19) | ((unsigned long)index - first);
		first += cache->string_sets[set];
	}
	return 0;
}

H3_ALIGN boolean h3_cache_resource_get(struct h3_cache *cache, long index, struct h3_resource *resource)
{
	unsigned char const *e;
	unsigned long control_offset, fixups;
	long fixup_count, i;
	short location;

	memset(resource, 0, sizeof(*resource));
	resource->page[0] = resource->page[1] = NONE;
	if (index < 0 || index >= cache->resource_count)
		return FALSE;
	e = h3_cache_at(cache, cache->resources + H3_ZONE_RESOURCE_SIZE * index, H3_ZONE_RESOURCE_SIZE);
	if (!e)
		return FALSE;
	resource->index = index;
	resource->type = e[0x12];
	control_offset = le32(e + 0x14);
	resource->control_size = le32(e + 0x18);
	location = (short)(e[0x22] | (e[0x23] << 8));
	resource->root = le32(e + 0x24) & 0x1FFFFFFFUL;
	if (control_offset > cache->info_size || resource->control_size > cache->info_size - control_offset ||
		!h3_cache_block(cache, cache->resources + H3_ZONE_RESOURCE_SIZE * index + 0x28, 8, &fixup_count, &fixups))
	{
		return FALSE;
	}
	resource->control = malloc(resource->control_size + 4);
	if (!resource->control || !h3_cache_read(cache, cache->info_address + control_offset, resource->control_size,
		resource->control))
	{
		h3_resource_free(resource);
		return FALSE;
	}
	if (cache->x360)
		h3x_swap32(resource->control, resource->control_size);
	for (i = 0; i < fixup_count; i++)
	{
		unsigned char const *f = h3_cache_at(cache, fixups + 8 * i, 8);
		unsigned long at = f ? le32(f) : 0xFFFFFFFFUL;

		if (at <= resource->control_size - 4 && resource->control_size >= 4)
			memcpy(resource->control + at, f + 4, 4);
	}
	if (cache->x360)
	{
		h3x_swap_control(resource->type < cache->resource_type_count ? cache->resource_types[resource->type] : NULL,
			resource->control, resource->control_size, resource->root);
	}
	if (location >= 0 && location < cache->location_count)
	{
		unsigned char const *l = h3_cache_at(cache, cache->locations + H3_PLAY_LOCATION_SIZE * location, H3_PLAY_LOCATION_SIZE);
		int k;

		/* (each part's own size: its size index at 0xC / 0xE, the play
		tag's sizes at 0x24 - 0x10 each, the overall size first) */
		for (k = 0; l && k < 2 && cache->sizes; k++)
		{
			short index = (short)(l[0xC + 2 * k] | (l[0xD + 2 * k] << 8));

			if (index >= 0 && index < cache->size_count)
				resource->part_size[k] = h3_cache_read32(cache, cache->sizes + 0x10 * (unsigned long)index);
		}
		for (k = 0; l && k < 2; k++)
		{
			short page = (short)(l[2 * k] | (l[2 * k + 1] << 8));
			unsigned long offset = le32(l + 4 + 4 * k);
			unsigned long size = h3_cache_page_size(cache, page);

			if (page >= 0 && size && offset <= size)
			{
				resource->page[k] = page;
				resource->offset[k] = offset;
				resource->size[k] = size - offset;
			}
		}
	}

	return TRUE;
}

H3_ALIGN boolean h3_resource_data_read(struct h3_cache *cache, struct h3_resource const *resource, unsigned long offset,
	unsigned long size, void *out)
{
	unsigned char *o = out;
	unsigned long first = resource->part_size[0] ? resource->part_size[0] : resource->size[0];

	if (offset < first)
	{
		unsigned long n = first - offset < size ? first - offset : size;

		if (resource->page[0] == NONE || offset + n > resource->size[0] ||
			!h3_cache_page_range_read(cache, resource->page[0], resource->offset[0] + offset, n, o))
		{
			return FALSE;
		}
		o += n;
		offset += n;
		size -= n;
	}
	if (!size)
		return TRUE;
	offset -= first;
	return resource->page[1] != NONE && offset + size <= resource->size[1] &&
		h3_cache_page_range_read(cache, resource->page[1], resource->offset[1] + offset, size, o);
}

H3_ALIGN void h3_resource_free(struct h3_resource *resource)
{
	free(resource->control);
	resource->control = NULL;
	resource->control_size = 0;
}

H3_ALIGN unsigned long h3_resource_read32(struct h3_resource const *resource, unsigned long offset)
{
	if (!resource->control || offset + 4 > resource->control_size || offset + 4 < offset)
		return 0;
	return le32(resource->control + offset);
}

H3_ALIGN boolean h3_resource_pointer(struct h3_resource const *resource, unsigned long offset, unsigned long *kind,
	unsigned long *target)
{
	unsigned long v;

	if (!resource->control || offset + 4 > resource->control_size)
		return FALSE;
	v = le32(resource->control + offset);
	/* (a fixup's type is its top three bits and its offset the other 29,
	as Halo 3 splits it: 1 the control, 2 the page's data, 3 the optional
	page's - c_tag_resource_cache_file_datum_handler::
	get_permanent_resource_root_address, e_tag_resource_fixup_type. Kinds
	2, 4 and 6 here are those types doubled, as when the top four bits
	were read: they agree for every offset under 256 MB. An Editing Kit
	level's geometry can pass it - Koi Swamp's index buffers start at 335
	MB, and read as kind 5 they were none) */
	*kind = (v >> 29) << 1;
	*target = v & 0x1FFFFFFFUL;
	if (*kind == 2 && *target >= resource->control_size)
		return FALSE;
	return *kind == 2 || *kind == 4 || *kind == 6;
}

H3_ALIGN unsigned long h3_cache_page_size(struct h3_cache *cache, long page)
{
	struct h3_file *file;
	unsigned long offset, compressed, size;

	return page_get(cache, page, &file, &offset, &compressed, &size) ? size : 0;
}

H3_ALIGN unsigned long h3_cache_page_record(struct h3_cache *cache, long page, unsigned char *out, unsigned long size)
{
	unsigned char const *p;

	if (page < 0 || page >= cache->page_count || size < H3_PLAY_PAGE_SIZE ||
		(p = h3_cache_at(cache, cache->pages + H3_PLAY_PAGE_SIZE * page, H3_PLAY_PAGE_SIZE)) == NULL)
	{
		return 0;
	}
	memcpy(out, p, H3_PLAY_PAGE_SIZE);
	return H3_PLAY_PAGE_SIZE;
}

/* (read_watch: the bytes between control's progress calls) */
#define H3_PROGRESS_BYTES (1024UL * 1024UL)

/* a window's bytes counted for control: FALSE if the read is to stop */
H3_ALIGN static boolean read_watch(struct h3_cache_read_control const *control, unsigned long bytes, unsigned long *since)
{
	if (!control)
		return TRUE;
	if (control->cancel && *control->cancel)
		return FALSE;
	*since += bytes;
	if (*since >= H3_PROGRESS_BYTES)
	{
		if (control->progress)
			control->progress(*since);
		*since = 0;
	}
	return TRUE;
}

/* (h3_cache_pages_read) a large raw deflate page kept inflated: the
sandbox's models are read one after another, each its own pass over the
same pages (Guardian's 134 MB bitmap page among them), and each pass
inflated again from the access point before its first byte to its last -
on MCC's files 20 s of a multiplayer level's make went to inflating the
same bytes again. A page of more than H3_ACCESS_PAGE_LEAST bytes can be
kept inflated as far as it has been asked for, its stream kept open to go
on from there, and its requests given their bytes from it. Only for
requests with no done call (a done call is made as its last byte comes, in
the order the stream gives them). Let go when the cache is trimmed or
closed, the oldest first past the budget: HALO_H3_PAGE_KEEP_MB (0, none,
by default; never on the Vita). Kept, the pages held 700 MB of a Halo 3
level's make on MCC's files; a pass now goes past the gaps between its
requests at the page's access points instead (h3_cache_pages_read), with
none kept */
H3_ALIGN static unsigned long long kept_budget(void)
{
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
	return 0;
#else
	enum { KEPT_DEFAULT_MB = 0 };
	static long long budget = -1;

	if (budget < 0)
	{
		char const *setting = getenv("HALO_H3_PAGE_KEEP_MB");

		budget = (setting ? (long long)strtol(setting, NULL, 10) : (long long)KEPT_DEFAULT_MB) * 1024LL * 1024LL;
		if (budget < 0)
			budget = 0;
	}
	return (unsigned long long)budget;
#endif
}

H3_ALIGN static void kept_let_go(struct h3_cache *cache, long index)
{
	struct h3_kept *k = &cache->kept[index];

	if (k->open)
		inflateEnd(&k->stream);
	kept_bytes_free(k->data);
	kept_bytes_free(k->in);
	cache->kept_bytes -= k->size;
	cache->kept[index] = cache->kept[--cache->kept_count];
}

H3_ALIGN static void kept_let_go_all(struct h3_cache *cache)
{
	if (cache->pages_inflated)
		platform_log("h3 cache: %s: the pages' reads inflated %llu KB, went past %llu KB at access points", cache->name,
			cache->pages_inflated / 1024, cache->pages_skipped / 1024);
	cache->pages_inflated = cache->pages_skipped = 0;
	if (cache->kept_count)
		platform_log("h3 cache: %s: %ld pages kept inflated let go (%llu KB, %llu KB given from them)", cache->name, cache->kept_count,
			cache->kept_bytes / 1024, cache->kept_served / 1024);
	while (cache->kept_count)
		kept_let_go(cache, cache->kept_count - 1);
	cache->kept_served = 0;
}

/* the page's kept inflation for these requests (NULL: not kept - the
stream read as before) */
H3_ALIGN static struct h3_kept *kept_for(struct h3_cache *cache, long page, unsigned long size,
	struct h3_page_request *const *requests, long count)
{
	unsigned long long budget = kept_budget();
	struct h3_kept *k;
	long i;

	if (!budget || size <= H3_ACCESS_PAGE_LEAST || size > budget)
		return NULL;
	for (i = 0; i < count; i++)
	{
		if (requests[i]->done || !requests[i]->size)
			return NULL;
	}
	for (i = 0; i < cache->kept_count; i++)
	{
		if (cache->kept[i].page == page)
		{
			cache->kept[i].age = ++cache->kept_clock;
			return cache->kept[i].failed ? NULL : &cache->kept[i];
		}
	}
	while (cache->kept_count && (cache->kept_count >= H3_KEPT_MAXIMUM || cache->kept_bytes + size > budget))
	{
		long oldest = 0;

		for (i = 1; i < cache->kept_count; i++)
		{
			if (cache->kept[i].age < cache->kept[oldest].age)
				oldest = i;
		}
		kept_let_go(cache, oldest);
	}
	k = &cache->kept[cache->kept_count];
	memset(k, 0, sizeof(*k));
	k->page = page;
	k->size = size;
	k->data = kept_bytes_alloc(size);
	k->in = kept_bytes_alloc(H3_WINDOW);
	if (!k->data || !k->in)
	{
		kept_bytes_free(k->data);
		kept_bytes_free(k->in);
		return NULL;
	}
	if (inflateInit2(&k->stream, -15) != Z_OK)
	{
		kept_bytes_free(k->data);
		kept_bytes_free(k->in);
		return NULL;
	}
	k->open = TRUE;
	k->age = ++cache->kept_clock;
	cache->kept_bytes += size;
	cache->kept_count++;
	return k;
}

/* the kept page inflated up to end (its stream gone on from where it
stopped), its access points kept as the stream's reads keep them */
H3_ALIGN static boolean kept_inflate_to(struct h3_cache *cache, struct h3_kept *k, struct h3_file *file, unsigned long offset,
	unsigned long compressed, unsigned long end, struct h3_cache_read_control const *control, unsigned long *since, boolean *stopped)
{
	struct h3_access *a = getenv("HALO_H3_PAGE_POINTS_OFF") ? NULL : access_of(cache, k->page);

	while (!k->failed && k->made < end && k->made < k->size)
	{
		unsigned long made;
		int status;

		if (k->stream.avail_in == 0)
		{
			unsigned long n = compressed > k->read ? (compressed - k->read < H3_WINDOW ? compressed - k->read : H3_WINDOW) : 0;

			if (!read_watch(control, n, since))
			{
				*stopped = TRUE;
				return FALSE;
			}
			if (!n || !file_seek(file->file, (unsigned long long)offset + k->read) || fread(k->in, 1, n, file->file) != n)
			{
				k->failed = TRUE;
				break;
			}
			k->read += n;
			k->stream.next_in = k->in;
			k->stream.avail_in = (uInt)n;
		}
		k->stream.next_out = k->data + k->made;
		k->stream.avail_out = (uInt)(k->size - k->made < H3_WINDOW ? k->size - k->made : H3_WINDOW);
		status = inflate(&k->stream, a ? Z_BLOCK : Z_NO_FLUSH);
		if (status != Z_OK && status != Z_STREAM_END && status != Z_BUF_ERROR)
		{
			k->failed = TRUE;
			break;
		}
		made = (unsigned long)(k->stream.next_out - (k->data + k->made));
		k->made += made;
		if (a && (k->stream.data_type & 128) && !(k->stream.data_type & 64) &&
			k->made >= (a->count ? a->points[a->count - 1].out : 0) + H3_ACCESS_SPAN)
		{
			unsigned long window = k->made < H3_ACCESS_WINDOW ? k->made : H3_ACCESS_WINDOW;

			access_add(cache, a, k->made, k->read - k->stream.avail_in, k->stream.data_type & 7, k->data + k->made - window, 0);
		}
		if (status == Z_STREAM_END || (!made && status == Z_BUF_ERROR && k->stream.avail_in))
			break;
	}
	return k->made >= end;
}

/* (h3_cache_pages_read) the last access point at or before out (NULL: none) */
H3_ALIGN static struct h3_access_point const *point_before(struct h3_access const *a, unsigned long out)
{
	long lo = 0, hi = a->count - 1, found = NONE;

	while (lo <= hi)
	{
		long middle = (lo + hi) / 2;

		if (a->points[middle].out <= out)
			found = middle, lo = middle + 1;
		else
			hi = middle - 1;
	}
	return found == NONE ? NULL : &a->points[found];
}

/* (h3_cache_pages_read) the first byte of the page still wanted by a request
from first on (sorted by offset), at or after at: FALSE if none is */
H3_ALIGN static boolean next_needed(struct h3_page_request *const *requests, long count, long first, unsigned long at,
	unsigned long *needed)
{
	long i;

	for (i = first; i < count; i++)
	{
		struct h3_page_request const *r = requests[i];

		if (r->got || r->offset + r->size <= at)
			continue;
		*needed = r->offset > at ? r->offset : at;
		return TRUE;
	}
	return FALSE;
}

/* (h3_cache_pages_read) a page's raw deflate stream begun (again) at an
access point (NULL: the page's start), the circle given its window */
H3_ALIGN static boolean stream_begin(z_stream *stream, struct h3_file *file, unsigned long offset,
	struct h3_access_point const *from, unsigned char *circle, unsigned long *at, unsigned long *read)
{
	if (inflateReset(stream) != Z_OK)
		return FALSE;
	stream->next_in = NULL;
	stream->avail_in = 0;
	*at = from ? from->out : 0;
	*read = from ? from->in : 0;
	if (!from)
		return file_seek(file->file, offset);
	if (!file_seek(file->file, (unsigned long long)offset + from->in - (from->bits ? 1 : 0)))
		return FALSE;
	if (from->bits)
	{
		int c = fgetc(file->file);

		if (c == EOF || inflatePrime(stream, from->bits, c >> (8 - from->bits)) != Z_OK)
			return FALSE;
	}
	if (from->window_size)
	{
		unsigned long n = from->window_size, start = (*at - n) % H3_ACCESS_WINDOW;
		unsigned long part = H3_ACCESS_WINDOW - start < n ? H3_ACCESS_WINDOW - start : n;

		if (inflateSetDictionary(stream, from->window, (uInt)n) != Z_OK)
			return FALSE;
		if (circle)
		{
			memcpy(circle + start, from->window, part);
			memcpy(circle, from->window + part, n - part);
		}
	}
	return TRUE;
}

H3_ALIGN static boolean pages_read(struct h3_cache *cache, struct h3_page_request *requests, long count, char *why,
	long why_size, struct h3_cache_read_control const *control, boolean scratch);

H3_ALIGN boolean h3_cache_pages_read(struct h3_cache *cache, struct h3_page_request *requests, long count, char *why,
	long why_size, struct h3_cache_read_control const *control)
{
	return pages_read(cache, requests, count, why, why_size, control, FALSE);
}

H3_ALIGN boolean h3_cache_pages_read_scratch(struct h3_cache *cache, struct h3_page_request *requests, long count, char *why,
	long why_size)
{
	return pages_read(cache, requests, count, why, why_size, NULL, TRUE);
}

H3_ALIGN static boolean pages_read(struct h3_cache *cache, struct h3_page_request *requests, long count, char *why,
	long why_size, struct h3_cache_read_control const *control, boolean scratch)
{
	struct h3_page_request **sorted = malloc((count + 1) * sizeof(*sorted));
	unsigned char *in = malloc(H3_WINDOW), *out = malloc(H3_WINDOW);
	long i, first;
	boolean ok = TRUE, stopped = FALSE;
	unsigned long since_progress = 0;

	if (!sorted || !in || !out)
	{
		free(sorted);
		free(in);
		free(out);
		why_set(why, why_size, "out of memory");
		return FALSE;
	}
	for (i = 0; i < count; i++)
	{
		sorted[i] = &requests[i];
		requests[i].got = FALSE;
	}
	qsort(sorted, count, sizeof(*sorted), request_compare);
	for (first = 0; first < count && ok; )
	{
		long page = sorted[first]->page, last;
		struct h3_file *file;
		unsigned long offset, compressed, size, end = 0;
		long next;
		struct h3_kept *kept;

		for (last = first; last < count && sorted[last]->page == page; last++)
		{
			/* (a request whose end is past 32 bits is no page's) */
			if (sorted[last]->offset + sorted[last]->size < sorted[last]->offset)
				end = ~0UL;
			else if (sorted[last]->offset + sorted[last]->size > end)
				end = sorted[last]->offset + sorted[last]->size;
		}
		if (!page_get(cache, page, &file, &offset, &compressed, &size) || end > size)
		{
			why_set(why, why_size, "a resource page is missing or damaged (is shared.map beside the map?)");
			ok = FALSE;
			break;
		}
		/* (h3vita) a request's buffer is made when its first byte arrives
		(requests_feed), not all of a page's here: a Halo 3 level's one pass
		over shared.map's page 228 named 2000 requests, 29 MB of buffers
		taken at once before a byte was inflated, while each is given to its
		done call - and freed or kept by it - as soon as it is whole */
		next = first;
		if (compressed == size)
		{
			/* stored: each read where it is */
			for (i = first; i < last && ok; i++)
			{
				if (!sorted[i]->out && !(sorted[i]->out = h2_heap_scratch_malloc(sorted[i]->size + 1)))
				{
					why_set(why, why_size, "out of memory");
					ok = FALSE;
				}
				else if (!read_watch(control, sorted[i]->size, &since_progress))
					ok = FALSE, stopped = TRUE;
				else if (!file_read_at(file->file, offset + sorted[i]->offset, sorted[i]->out, sorted[i]->size))
					ok = FALSE;
				else
				{
					sorted[i]->got = TRUE;
					if (sorted[i]->done)
						sorted[i]->done(sorted[i]->context, sorted[i]);
				}
			}
		}
		else if ((kept = kept_for(cache, page, size, sorted + first, last - first)) != NULL)
		{
			/* (a large page kept inflated: kept_for) */
			if (!kept_inflate_to(cache, kept, file, offset, compressed, end, control, &since_progress, &stopped))
			{
				why_set(why, why_size, stopped ? "it was stopped" : "a resource page cannot be inflated");
				ok = FALSE;
			}
			else if (!requests_feed(sorted + 0, last, &next, 0, kept->data, end, scratch))
			{
				why_set(why, why_size, "out of memory");
				ok = FALSE;
			}
			else
				cache->kept_served += end;
		}
		else
		{
			/* raw deflate: inflated a window at a time up to the last byte
			wanted - from the page's last access point before the first byte
			wanted (h3_cache_page_range_read's), the points kept as it goes
			on a page of more than H3_ACCESS_PAGE_LEAST bytes: a page read
			again (the sandbox reads Guardian's 134 MB bitmap page for model
			after model) is not inflated again from its start */
			z_stream stream;
			unsigned long read = 0, at = 0;
			int status = Z_OK;
			struct h3_access *a = size > H3_ACCESS_PAGE_LEAST && !getenv("HALO_H3_PAGE_POINTS_OFF") ? access_of(cache, page) : NULL;
			unsigned char *circle = a ? malloc(H3_ACCESS_WINDOW) : NULL;

			if (!circle)
				a = NULL;
			memset(&stream, 0, sizeof(stream));
			if (inflateInit2(&stream, -15) != Z_OK)
				ok = FALSE;
			else
				ok = stream_begin(&stream, file, offset, a ? point_before(a, sorted[first]->offset) : NULL, circle, &at, &read);
			while (ok && at < end && status != Z_STREAM_END)
			{
				unsigned long needed;

				/* (a gap before the next byte wanted with an access point in
				it: begun again there, the gap not inflated - a model's
				requests are a few ranges spread over a page of a hundred
				megabytes, read once more for each model) */
				if (a && next_needed(sorted, last, next, at, &needed) && needed > at)
				{
					struct h3_access_point const *from = point_before(a, needed);

					if (from && from->out > at)
					{
						cache->pages_skipped += from->out - at;
						if (!stream_begin(&stream, file, offset, from, circle, &at, &read))
						{
							ok = FALSE;
							break;
						}
						status = Z_OK;
					}
				}
				if (stream.avail_in == 0)
				{
					unsigned long n = compressed - read < H3_WINDOW ? compressed - read : H3_WINDOW;

					if (!read_watch(control, n, &since_progress))
					{
						ok = FALSE;
						stopped = TRUE;
						break;
					}
					if (!n || fread(in, 1, n, file->file) != n)
					{
						ok = FALSE;
						break;
					}
					read += n;
					stream.next_in = in;
					stream.avail_in = (uInt)n;
				}
				stream.next_out = out;
				stream.avail_out = H3_WINDOW;
				status = inflate(&stream, a ? Z_BLOCK : Z_NO_FLUSH);
				if (status != Z_OK && status != Z_STREAM_END && status != Z_BUF_ERROR)
				{
					ok = FALSE;
					break;
				}
				if (H3_WINDOW - stream.avail_out)
				{
					unsigned long made = H3_WINDOW - stream.avail_out;

					if (!requests_feed(sorted + 0, last, &next, at, out, made, scratch))
					{
						why_set(why, why_size, "out of memory");
						ok = FALSE;
						break;
					}
					if (a)
					{
						/* (the circle: the output's last H3_ACCESS_WINDOW bytes) */
						unsigned long k = made > H3_ACCESS_WINDOW ? made - H3_ACCESS_WINDOW : 0;

						for (; k < made; )
						{
							unsigned long place = (at + k) % H3_ACCESS_WINDOW;
							unsigned long n = H3_ACCESS_WINDOW - place < made - k ? H3_ACCESS_WINDOW - place : made - k;

							memcpy(circle + place, out + k, n);
							k += n;
						}
					}
					at += made;
					cache->pages_inflated += made;
				}
				if (a && (stream.data_type & 128) && !(stream.data_type & 64) &&
					at >= (a->count ? a->points[a->count - 1].out : 0) + H3_ACCESS_SPAN)
				{
					access_add(cache, a, at, read - stream.avail_in, stream.data_type & 7, circle, at % H3_ACCESS_WINDOW);
				}
			}
			inflateEnd(&stream);
			free(circle);
			if (ok && at < end)
				ok = FALSE;
			if (!ok)
				why_set(why, why_size, stopped ? "it was stopped" : "a resource page cannot be inflated");
		}
		first = last;
	}
	free(sorted);
	free(in);
	free(out);

	return ok;
}

/* ---------- public code: a page read where it is used */

/* the access points of a page, made when first asked for (NULL: out of
memory, or too many pages) */
H3_ALIGN static struct h3_access *access_of(struct h3_cache *cache, long page)
{
	long i;

	for (i = 0; i < cache->access_count; i++)
	{
		if (cache->access[i].page == page)
			return &cache->access[i];
	}
	if (cache->access_count >= H3_ACCESS_PAGES_MAXIMUM)
		return NULL;
	if (!(cache->access_count & 63))
	{
		struct h3_access *grown = realloc(cache->access, (size_t)(cache->access_count + 64) * sizeof(*grown));

		if (!grown)
			return NULL;
		cache->access = grown;
	}
	memset(&cache->access[cache->access_count], 0, sizeof(cache->access[0]));
	cache->access[cache->access_count].page = page;
	return &cache->access[cache->access_count++];
}

/* an access point at out (the window the circular buffer's last bytes);
nothing if there is no memory for it (the reads then begin further back) */
H3_ALIGN static void access_add(struct h3_cache *cache, struct h3_access *a, unsigned long out, unsigned long in, int bits,
	unsigned char const *circle, unsigned long circle_at)
{
	struct h3_access_point *p;
	unsigned long size = out < H3_ACCESS_WINDOW ? out : H3_ACCESS_WINDOW;
	unsigned char *window;

	if (a->count >= a->capacity)
	{
		long capacity = a->capacity ? 2 * a->capacity : 16;
		struct h3_access_point *grown = realloc(a->points, (size_t)capacity * sizeof(*grown));

		if (!grown)
			return;
		a->points = grown;
		a->capacity = capacity;
	}
	window = h2_heap_scratch_malloc(size ? size : 1);
	if (!window)
		return;
	/* (the circle holds the output's last H3_ACCESS_WINDOW bytes, the
	newest before circle_at) */
	if (size == H3_ACCESS_WINDOW)
	{
		memcpy(window, circle + circle_at, H3_ACCESS_WINDOW - circle_at);
		memcpy(window + (H3_ACCESS_WINDOW - circle_at), circle, circle_at);
	}
	else
		memcpy(window, circle, size);
	p = &a->points[a->count++];
	p->out = out;
	p->in = in;
	p->bits = bits;
	p->window_size = size;
	p->window = window;
	cache->access_bytes += size;
}

H3_ALIGN boolean h3_cache_page_range_read(struct h3_cache *cache, long page, unsigned long offset, unsigned long size, void *out)
{
	struct h3_file *file;
	unsigned long file_offset, compressed, total;
	struct h3_access *a;
	struct h3_access_point const *from = NULL;
	unsigned char *in, *circle;
	unsigned long end = offset + size, at, used_in, read_to;
	z_stream stream;
	int status = Z_OK;
	long k;
	boolean ok = TRUE;

	if (!cache || !out || end < offset || !page_get(cache, page, &file, &file_offset, &compressed, &total) || end > total)
		return FALSE;
	if (!size)
		return TRUE;
	if (compressed == total)
		return file_read_at(file->file, file_offset + offset, out, size);
	a = access_of(cache, page);
	/* (the last point at or before the offset) */
	for (k = a ? a->count - 1 : -1; k >= 0; k--)
	{
		if (a->points[k].out <= offset)
		{
			from = &a->points[k];
			break;
		}
	}
	in = malloc(H3_WINDOW);
	circle = malloc(H3_ACCESS_WINDOW);
	if (!in || !circle)
	{
		free(in);
		free(circle);
		return FALSE;
	}
	memset(&stream, 0, sizeof(stream));
	if (inflateInit2(&stream, -15) != Z_OK)
	{
		free(in);
		free(circle);
		return FALSE;
	}
	at = from ? from->out : 0;
	used_in = read_to = from ? from->in : 0;
	if (!file_seek(file->file, (unsigned long long)file_offset + used_in - (from && from->bits ? 1 : 0)))
		ok = FALSE;
	if (ok && from && from->bits)
	{
		int c = fgetc(file->file);

		ok = c != EOF && inflatePrime(&stream, from->bits, c >> (8 - from->bits)) == Z_OK;
	}
	if (ok && from && from->window_size)
		ok = inflateSetDictionary(&stream, from->window, (uInt)from->window_size) == Z_OK;
	/* (the circle: the output, the last H3_ACCESS_WINDOW bytes of it; its
	place the output's offset modulo its size) */
	if (ok && from && from->window_size)
	{
		unsigned long n = from->window_size, start = (at - n) % H3_ACCESS_WINDOW, first = H3_ACCESS_WINDOW - start < n ? H3_ACCESS_WINDOW - start : n;

		memcpy(circle + start, from->window, first);
		memcpy(circle, from->window + first, n - first);
	}
	while (ok && at < end && status != Z_STREAM_END)
	{
		unsigned long place = at % H3_ACCESS_WINDOW, made;

		if (stream.avail_in == 0)
		{
			/* (used_in counts what inflate took; the file is read ahead of
			it, to read_to) */
			unsigned long left = compressed > read_to ? compressed - read_to : 0, n;

			n = left < H3_WINDOW ? left : H3_WINDOW;
			if (!n || fread(in, 1, n, file->file) != n)
			{
				ok = FALSE;
				break;
			}
			read_to += n;
			stream.next_in = in;
			stream.avail_in = (uInt)n;
		}
		stream.next_out = circle + place;
		stream.avail_out = (uInt)(H3_ACCESS_WINDOW - place);
		{
			uInt before_in = stream.avail_in;

			status = inflate(&stream, Z_BLOCK);
			used_in += before_in - stream.avail_in;
		}
		if (status != Z_OK && status != Z_STREAM_END && status != Z_BUF_ERROR)
		{
			ok = FALSE;
			break;
		}
		made = (H3_ACCESS_WINDOW - place) - stream.avail_out;
		/* (the wanted bytes among those made) */
		if (made && at + made > offset && at < end)
		{
			unsigned long first = at > offset ? at : offset, last = at + made < end ? at + made : end;

			memcpy((unsigned char *)out + (first - offset), circle + place + (first - at), last - first);
		}
		at += made;
		cache->access_inflated += made;
		/* (a block's end, not the last: a point there, past the last one by the span) */
		if (a && (stream.data_type & 128) && !(stream.data_type & 64) &&
			at >= (a->count ? a->points[a->count - 1].out : 0) + H3_ACCESS_SPAN)
		{
			access_add(cache, a, at, used_in, stream.data_type & 7, circle, at % H3_ACCESS_WINDOW);
		}
		if (!made && status == Z_BUF_ERROR && stream.avail_in)
		{
			ok = FALSE;
			break;
		}
	}
	inflateEnd(&stream);
	free(in);
	free(circle);
	return ok && at >= end;
}

H3_ALIGN unsigned long h3_cache_access_bytes(struct h3_cache const *cache)
{
	return cache ? cache->access_bytes : 0;
}

H3_ALIGN unsigned long long h3_cache_access_inflated(struct h3_cache const *cache)
{
	return cache ? cache->access_inflated : 0;
}

H3_ALIGN void h3_cache_access_keep(struct h3_cache *cache, long const *pages, long page_count)
{
	long i, kept = 0;

	if (!cache)
		return;
	for (i = 0; i < cache->access_count; i++)
	{
		struct h3_access *a = &cache->access[i];
		long k;
		boolean wanted = FALSE;

		for (k = 0; k < page_count && !wanted; k++)
			wanted = pages[k] == a->page;
		if (wanted)
		{
			cache->access[kept++] = *a;
			continue;
		}
		for (k = 0; k < a->count; k++)
		{
			cache->access_bytes -= a->points[k].window_size;
			free(a->points[k].window);
		}
		free(a->points);
	}
	cache->access_count = kept;
}

H3_ALIGN long h3_cache_locale_count(struct h3_cache *cache)
{
	if (!cache->locale_tried)
		locale_read(cache);
	return cache->locale_count;
}

H3_ALIGN char const *h3_cache_locale_text_at(struct h3_cache *cache, long index, unsigned long *string_id)
{
	if (!cache->locale_tried)
		locale_read(cache);
	if (index < 0 || index >= cache->locale_count || cache->locale_offsets[index] >= cache->locale_size)
		return NULL;
	if (string_id)
		*string_id = cache->locale_ids[index];
	return cache->locale_data + cache->locale_offsets[index];
}

H3_ALIGN struct native_tags *h3_cache_tags(struct h3_cache *cache)
{
	return cache && cache->tags_ready ? &cache->tags : NULL;
}

H3_ALIGN boolean h3_cache_in_place(struct h3_cache const *cache)
{
	return cache && (cache->in_place || (cache->x360 && cache->section));
}

H3_ALIGN void h3_cache_shared_pages_check(struct h3_cache *cache, struct h3_cache_shared_check *check)
{
	long page, step, next;

	memset(check, 0, sizeof(*check));
	if (!cache)
		return;
	check->zone_layout = cache->pages_in_file;
	for (page = 0; page < cache->page_count; page++)
	{
		unsigned char const *p = h3_cache_at(cache, cache->pages + H3_PLAY_PAGE_SIZE * page, H3_PLAY_PAGE_SIZE);

		if (p && (short)(p[4] | (p[5] << 8)) >= 0 && le32(p + 0xC))
		{
			check->shared_pages++;
			check->stored_pages += (signed char)p[3] < 0;
		}
	}
	if (!check->shared_pages)
		return;
	step = check->shared_pages / H3_CACHE_CHECK_SAMPLES;
	if (step < 1)
		step = 1;
	for (page = 0, next = 0; page < cache->page_count && check->sampled < H3_CACHE_CHECK_SAMPLES; page++)
	{
		unsigned char const *p = h3_cache_at(cache, cache->pages + H3_PLAY_PAGE_SIZE * page, H3_PLAY_PAGE_SIZE);
		struct h3_file *file;
		unsigned long offset, compressed, size;
		short shared;
		boolean ok;

		if (!p || (shared = (short)(p[4] | (p[5] << 8))) < 0 || !le32(p + 0xC))
			continue;
		if (next++ % step)
			continue;
		check->sampled++;
		ok = page_get(cache, page, &file, &offset, &compressed, &size);
		if (ok && compressed == size)
		{
			/* (stored: its bytes can't be checked, only where they lie) */
			if (cache->pages_in_file && !file_sections_empty(file))
				check->stored_in_sectioned = TRUE;
		}
		else if (ok)
			ok = page_inflates(file, offset, compressed, size, 4UL << 20);
		if (!ok)
		{
			if (!check->failed++ && shared < cache->shared_count)
				snprintf(check->failed_file, sizeof(check->failed_file), "%s", cache->shared_names[shared]);
		}
	}
	platform_log("h3 cache: %s: %ld pages in shared files (%ld stored), %ld of them read, %ld failed%s%s", cache->name,
		check->shared_pages, check->stored_pages, check->sampled, check->failed, check->failed ? " - the first in " : "",
		check->failed_file);
}

/* ---------- the recorder (h3_cache.h) */

H3_ALIGN boolean h3_cache_record_begin(struct h3_cache *cache)
{
	pthread_mutex_lock(&record_lock);
	if (recording)
	{
		pthread_mutex_unlock(&record_lock);
		return FALSE;
	}
	record.cache = cache;
	record.thread = pthread_self();
	record.count = 0;
	record.failed = FALSE;
	recording = 1;
	pthread_mutex_unlock(&record_lock);
	return TRUE;
}

H3_ALIGN static int note_compare(void const *x, void const *y)
{
	struct h3_cache_note const *a = x, *b = y;

	if (a->kind != b->kind)
		return a->kind < b->kind ? -1 : 1;
	if (a->a != b->a)
		return a->a < b->a ? -1 : 1;
	if (a->b != b->b)
		return a->b < b->b ? -1 : 1;
	return 0;
}

H3_ALIGN boolean h3_cache_record_end(struct h3_cache *cache, struct h3_cache_note **notes, long *count, unsigned long long *sum)
{
	long i, kept = 0;
	boolean ok;

	*notes = NULL;
	*count = 0;
	*sum = 0;
	pthread_mutex_lock(&record_lock);
	if (!recording || record.cache != cache || !pthread_equal(pthread_self(), record.thread))
	{
		pthread_mutex_unlock(&record_lock);
		return FALSE;
	}
	recording = 0;
	ok = !record.failed;
	if (ok && record.count)
	{
		qsort(record.notes, (size_t)record.count, sizeof(*record.notes), note_compare);
		for (i = 0; i < record.count; i++)
		{
			struct h3_cache_note const *n = &record.notes[i];
			struct h3_cache_note *last = kept ? &record.notes[kept - 1] : NULL;

			if (last && last->kind == n->kind && n->kind == H3_CACHE_NOTE_RANGE && n->a <= (unsigned long)last->a + last->b)
			{
				if ((unsigned long)n->a + n->b > (unsigned long)last->a + last->b)
					last->b = n->a + n->b - last->a;
				continue;
			}
			if (last && last->kind == n->kind && last->a == n->a && last->b == n->b)
				continue;
			record.notes[kept++] = *n;
		}
		*notes = malloc((size_t)kept * sizeof(**notes));
		if (*notes)
		{
			if (kept)
				memcpy(*notes, record.notes, (size_t)kept * sizeof(**notes));
			*count = kept;
		}
		else
			ok = FALSE;
	}
	free(record.notes);
	record.notes = NULL;
	record.count = record.capacity = 0;
	record.cache = NULL;
	pthread_mutex_unlock(&record_lock);
	if (ok)
		*sum = h3_cache_record_sum(cache, *notes, *count);
	return ok;
}

H3_ALIGN static unsigned long long record_mix(unsigned long long h, void const *bytes, unsigned long size)
{
	unsigned char const *b = bytes;
	unsigned long i;

	for (i = 0; i < size; i++)
		h = (h ^ b[i]) * 1099511628211ULL;
	return h;
}

H3_ALIGN static unsigned long long record_mix_word(unsigned long long h, unsigned long word)
{
	unsigned char b[4];

	b[0] = (unsigned char)word;
	b[1] = (unsigned char)(word >> 8);
	b[2] = (unsigned char)(word >> 16);
	b[3] = (unsigned char)(word >> 24);
	return record_mix(h, b, 4);
}

H3_ALIGN unsigned long long h3_cache_record_sum(struct h3_cache *cache, struct h3_cache_note const *notes, long count)
{
	unsigned long long h = 14695981039346656037ULL;
	unsigned char buffer[4096];
	long i;

	h = record_mix_word(h, (unsigned long)count);
	for (i = 0; i < count; i++)
	{
		struct h3_cache_note const *n = &notes[i];

		h = record_mix_word(h, n->kind);
		h = record_mix_word(h, n->a);
		h = record_mix_word(h, n->b);
		switch (n->kind)
		{
			case H3_CACHE_NOTE_RANGE:
			{
				unsigned long at = n->a, left = n->b;

				while (left)
				{
					unsigned long size = left < sizeof(buffer) ? left : (unsigned long)sizeof(buffer);

					if (!h3_cache_read(cache, at, size, buffer))
					{
						h = record_mix_word(h, 0xFFFFFFFFUL);
						break;
					}
					h = record_mix(h, buffer, size);
					at += size;
					left -= size;
				}
				break;
			}
			case H3_CACHE_NOTE_TAG:
			{
				struct h3_cache_tag tag;

				if (h3_cache_tag_get(cache, (long)n->a, &tag))
				{
					h = record_mix_word(h, tag.group_tag);
					h = record_mix_word(h, tag.address);
				}
				else
					h = record_mix_word(h, 0xFFFFFFFFUL);
				break;
			}
			case H3_CACHE_NOTE_NAME:
			{
				char const *name = h3_cache_tag_name(cache, (long)n->a);

				h = record_mix(h, name, (unsigned long)strlen(name) + 1);
				break;
			}
			case H3_CACHE_NOTE_STRING:
			{
				char const *text = h3_cache_string(cache, n->a);

				h = record_mix(h, text, (unsigned long)strlen(text) + 1);
				break;
			}
			default:
				h = record_mix_word(h, 0xFFFFFFFEUL);
				break;
		}
	}
	return h;
}
