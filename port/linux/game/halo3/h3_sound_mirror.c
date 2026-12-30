/*
H3_SOUND_MIRROR.C

Halo 3's sound on a build that plays the levels' sound packs (no XMA2
decoder: the Vita) reads the level's tags all match - each sound's
definition the first time it plays, the looping sounds as they start, the
gestalt's blocks, the materials' effects, the acoustics - from the map's tag
section. With an Xbox 360 map that is the section translated whole, 17-23 MB,
held as long as the sound's cache is open. The mirror keeps what the sound
reads instead, so the cache can be closed and the translation let go
(port/linux/game/halo3/h3_settle.c):

  - from the level's load, every byte range the sound reads is noted;
  - when the mirror is made, the sound walks what it may read later
    (h3_sound1.c h3_sound1_mirror_walk: every sound tag, the clusters'
    acoustics), and to that are added the data of every tag of the groups the
    sound reads (from the tag's address to the next tag's: a tag's blocks
    lie there in these maps), the tags' table and names, and the string ids
    asked for;
  - those ranges are copied into one block, a few MB; from then on the
    sound's reads of that cache are answered from it. A read the mirror does
    not hold answers nothing (as a tag the map lacks: that sound is not
    played) and is counted, the first ones logged.

HALO_H3_SOUND_MIRROR=0 in the environment: no mirror, the cache stays open as
before. HALO_H3_SOUND_MIRROR_GROUPS: the groups whose tags are copied whole,
four-letter names with commas between.
*/

#define H3_SOUND_MIRROR_UNIT

#include "cseries.h"
#include "h3_cache.h"
#include "h3_sound_mirror.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

/* (the C library's allocator, not the engine's debug one the game's headers
name: on the 64-bit console builds the modes' heap, inside the window, as
h3_sound1.c's) */
#undef malloc
#undef free
#undef realloc
#undef calloc
#ifdef HALO_64BIT
#include "h2_heap.h"
#endif

void platform_log(char const *format, ...);
/* (the 64-bit builds compile the units as strict C, which hides it) */
int pthread_mutexattr_settype(pthread_mutexattr_t *attributes, int kind);

/* the groups copied whole by default: the sounds, the looping sounds, the
gestalt, the classes and environments, the materials' effects and their
effects, particles and damage, the units' and items' tags the sound reads
its sounds from, their models (markers) and collision models (the contacts'
materials), and the globals (the materials the footsteps and impacts ask) */
#define H3SM_GROUPS "snd!,lsnd,ugh!,sncl,snde,foot,effe,prt3,jpt!,weap,vehi,bipd,proj,eqip,scen,mach,ctrl,bloc,crea,devi,ssce,matg,hlmt,coll"
/* a tag's data copied whole up to this much (the next tag's address may be
far: the last tag, a gap) */
#define H3SM_TAG_MOST (512UL * 1024UL)

struct h3sm_range
{
	unsigned long start, size;
};

struct h3sm_run
{
	unsigned long start, size, offset;
};

struct h3sm_string
{
	unsigned long id;
	long offset;
};

static struct
{
	pthread_mutex_t lock;
	boolean locked_made;
	struct h3_cache *cache;     /* the level's map, while noted or mirrored */
	boolean frozen;
	/* the noted ranges */
	struct h3sm_range *ranges;
	long range_count, range_capacity;
	/* the string ids asked */
	unsigned long *string_ids;
	long string_id_count, string_id_capacity;
	/* a block's pointer to its address: (pointer << 2) - virtual_base */
	unsigned long long virtual_base;
	boolean virtual_base_known;
	/* the mirror */
	unsigned char *bytes;
	unsigned long byte_count;
	struct h3sm_run *runs;
	long run_count;
	long tag_count;
	unsigned long *tag_groups, *tag_addresses;
	long *name_offsets;
	char *names;
	unsigned long (*by_address)[2];  /* the tags with data, by address: their address and index */
	long by_address_count;
	struct h3sm_string *strings;
	long string_count;
	char *string_text;
	unsigned long misses;
} h3sm;

static void h3sm_lock(void)
{
	if (!h3sm.locked_made)
	{
		pthread_mutexattr_t attributes;

		pthread_mutexattr_init(&attributes);
#if defined(__GLIBC__)
		pthread_mutexattr_settype(&attributes, PTHREAD_MUTEX_RECURSIVE_NP);
#else
		pthread_mutexattr_settype(&attributes, PTHREAD_MUTEX_RECURSIVE);
#endif
		pthread_mutex_init(&h3sm.lock, &attributes);
		pthread_mutexattr_destroy(&attributes);
		h3sm.locked_made = TRUE;
	}
	pthread_mutex_lock(&h3sm.lock);
}

static void h3sm_unlock(void)
{
	pthread_mutex_unlock(&h3sm.lock);
}

static boolean h3sm_wanted(void)
{
	char const *setting = getenv("HALO_H3_SOUND_MIRROR");

	return !(setting && !atoi(setting));
}

static void h3sm_forget(void)
{
	free(h3sm.ranges);
	free(h3sm.string_ids);
	free(h3sm.bytes);
	free(h3sm.runs);
	free(h3sm.tag_groups);
	free(h3sm.tag_addresses);
	free(h3sm.name_offsets);
	free(h3sm.names);
	free(h3sm.strings);
	free(h3sm.string_text);
	free(h3sm.by_address);
	h3sm.by_address = NULL;
	h3sm.by_address_count = 0;
	h3sm.ranges = NULL;
	h3sm.string_ids = NULL;
	h3sm.bytes = NULL;
	h3sm.runs = NULL;
	h3sm.tag_groups = h3sm.tag_addresses = NULL;
	h3sm.name_offsets = NULL;
	h3sm.names = NULL;
	h3sm.strings = NULL;
	h3sm.string_text = NULL;
	h3sm.range_count = h3sm.range_capacity = h3sm.string_id_count = h3sm.string_id_capacity = 0;
	h3sm.byte_count = 0;
	h3sm.run_count = h3sm.tag_count = h3sm.string_count = 0;
	h3sm.virtual_base_known = FALSE;
	h3sm.frozen = FALSE;
	h3sm.cache = NULL;
	h3sm.misses = 0;
}

void h3sm_level_begin(struct h3_cache *cache)
{
	h3sm_lock();
	h3sm_forget();
	if (h3sm_wanted())
		h3sm.cache = cache;
	h3sm_unlock();
}

void h3sm_level_end(void)
{
	h3sm_lock();
	if (h3sm.frozen)
		platform_log("h3 sound mirror: let go (%lu KB, %lu reads it could not answer)", h3sm.byte_count / 1024, h3sm.misses);
	h3sm_forget();
	h3sm_unlock();
}

/* (h3_sound.c, the cache closed) the cache the mirror answers for named again: a pointer no one dereferences */
void h3sm_rebind(struct h3_cache *cache)
{
	h3sm_lock();
	h3sm.cache = cache;
	h3sm_unlock();
}

boolean h3sm_frozen(void)
{
	return h3sm.frozen;
}

unsigned long h3sm_misses(void)
{
	return h3sm.misses;
}

/* (the lock held) a range noted */
static void note_range(unsigned long start, unsigned long size)
{
	struct h3sm_range *last;

	if (!size)
		return;
	last = h3sm.range_count ? &h3sm.ranges[h3sm.range_count - 1] : NULL;
	if (last && start >= last->start && start <= last->start + last->size)
	{
		if (start + size > last->start + last->size)
			last->size = start + size - last->start;
		return;
	}
	if (h3sm.range_count >= h3sm.range_capacity)
	{
		long capacity = h3sm.range_capacity ? 2 * h3sm.range_capacity : 4096;
		struct h3sm_range *grown = realloc(h3sm.ranges, (size_t)capacity * sizeof(*grown));

		if (!grown)
			return;
		h3sm.ranges = grown;
		h3sm.range_capacity = capacity;
	}
	h3sm.ranges[h3sm.range_count].start = start;
	h3sm.ranges[h3sm.range_count].size = size;
	h3sm.range_count++;
}

static boolean noting(struct h3_cache const *cache)
{
	return cache && cache == h3sm.cache && !h3sm.frozen;
}

static boolean mirrored(struct h3_cache const *cache)
{
	return cache && cache == h3sm.cache && h3sm.frozen;
}

/* (frozen) the mirror's bytes of a range, NULL (and counted) if it has not all of it */
static unsigned char const *mirror_bytes(unsigned long address, unsigned long size)
{
	long low = 0, high = h3sm.run_count - 1, found = -1;

	while (low <= high)
	{
		long middle = (low + high) / 2;

		if (h3sm.runs[middle].start <= address)
		{
			found = middle;
			low = middle + 1;
		}
		else
			high = middle - 1;
	}
	if (found >= 0 && address - h3sm.runs[found].start + size <= h3sm.runs[found].size)
		return h3sm.bytes + h3sm.runs[found].offset + (address - h3sm.runs[found].start);
	if (h3sm.misses++ < 24)
	{
		/* (the tag whose data it is in, as far as the addresses tell) */
		long tag = NONE;

		low = 0;
		high = h3sm.by_address_count - 1;
		while (low <= high)
		{
			long middle = (low + high) / 2;

			if (h3sm.by_address[middle][0] <= address)
			{
				tag = (long)h3sm.by_address[middle][1];
				low = middle + 1;
			}
			else
				high = middle - 1;
		}
		platform_log("h3 sound mirror: a read it does not hold: %lu bytes at %08lx (after tag %ld, %c%c%c%c %s)", size, address, tag,
			tag != NONE ? (int)(char)(h3sm.tag_groups[tag] >> 24) : '-', tag != NONE ? (int)(char)(h3sm.tag_groups[tag] >> 16) : '-',
			tag != NONE ? (int)(char)(h3sm.tag_groups[tag] >> 8) : '-', tag != NONE ? (int)(char)h3sm.tag_groups[tag] : '-',
			tag != NONE && h3sm.name_offsets[tag] >= 0 ? h3sm.names + h3sm.name_offsets[tag] : "");
	}
	return NULL;
}

boolean h3sm_read(struct h3_cache *cache, unsigned long address, unsigned long size, void *out)
{
	boolean ok;

	if (mirrored(cache))
	{
		unsigned char const *p = mirror_bytes(address, size);

		if (!p)
			return FALSE;
		memcpy(out, p, size);
		return TRUE;
	}
	ok = h3_cache_read(cache, address, size, out);
	if (ok && noting(cache))
	{
		h3sm_lock();
		note_range(address, size);
		h3sm_unlock();
	}
	return ok;
}

void const *h3sm_at(struct h3_cache *cache, unsigned long address, unsigned long size)
{
	void const *p;

	if (mirrored(cache))
		return mirror_bytes(address, size);
	p = h3_cache_at(cache, address, size);
	if (p && noting(cache))
	{
		h3sm_lock();
		note_range(address, size);
		h3sm_unlock();
	}
	return p;
}

static unsigned long le32_of(unsigned char const *b)
{
	return (unsigned long)b[0] | (unsigned long)b[1] << 8 | (unsigned long)b[2] << 16 | (unsigned long)b[3] << 24;
}

unsigned long h3sm_read32(struct h3_cache *cache, unsigned long address)
{
	unsigned char b[4];

	if (!mirrored(cache) && !noting(cache))
		return h3_cache_read32(cache, address);
	return h3sm_read(cache, address, 4, b) ? le32_of(b) : 0;
}

short h3sm_read16(struct h3_cache *cache, unsigned long address)
{
	unsigned char b[2];

	if (!mirrored(cache) && !noting(cache))
		return h3_cache_read16(cache, address);
	return h3sm_read(cache, address, 2, b) ? (short)(b[0] | b[1] << 8) : 0;
}

float h3sm_readf(struct h3_cache *cache, unsigned long address)
{
	unsigned long bits;
	float value;

	if (!mirrored(cache) && !noting(cache))
		return h3_cache_readf(cache, address);
	bits = h3sm_read32(cache, address);
	memcpy(&value, &bits, sizeof(value));
	return value;
}

int h3sm_block(struct h3_cache *cache, unsigned long address, unsigned long element_size, long *count, unsigned long *elements)
{
	unsigned char b[8];
	long n;

	if (!mirrored(cache))
	{
		boolean ok = h3_cache_block(cache, address, element_size, count, elements);

		if (ok && noting(cache))
		{
			h3sm_lock();
			note_range(address, 8);
			/* (the pointer's base, once: every block's address from its pointer after) */
			if (!h3sm.virtual_base_known && *count > 0 && h3_cache_read(cache, address, 8, b))
			{
				h3sm.virtual_base = ((unsigned long long)le32_of(b + 4) << 2) - *elements;
				h3sm.virtual_base_known = TRUE;
			}
			h3sm_unlock();
		}
		return ok;
	}
	*count = 0;
	*elements = 0;
	if (!h3sm_read(cache, address, 8, b))
		return FALSE;
	n = (long)le32_of(b);
	if (n == 0)
		return TRUE;
	if (n < 0 || n > 0x1000000 || !h3sm.virtual_base_known || ((unsigned long long)le32_of(b + 4) << 2) < h3sm.virtual_base)
		return FALSE;
	*count = n;
	*elements = (unsigned long)(((unsigned long long)le32_of(b + 4) << 2) - h3sm.virtual_base);
	return TRUE;
}

long h3sm_tag_from_datum(struct h3_cache const *cache, unsigned long datum)
{
	long index = (long)(datum & 0xFFFF);

	if (!mirrored(cache))
		return h3_cache_tag_from_datum(cache, datum);
	if (datum == 0xFFFFFFFFUL || index >= h3sm.tag_count || !h3sm.tag_addresses[index])
		return NONE;
	return index;
}

long h3sm_reference(struct h3_cache *cache, unsigned long address)
{
	if (!mirrored(cache) && !noting(cache))
		return h3_cache_reference(cache, address);
	return h3sm_tag_from_datum(cache, h3sm_read32(cache, address + 0xC));
}

long h3sm_tag_count(struct h3_cache const *cache)
{
	return mirrored(cache) ? h3sm.tag_count : h3_cache_tag_count(cache);
}

int h3sm_tag_get(struct h3_cache const *cache, long index, struct h3_cache_tag *tag)
{
	if (!mirrored(cache))
		return h3_cache_tag_get(cache, index, tag);
	if (index < 0 || index >= h3sm.tag_count || !h3sm.tag_addresses[index])
		return FALSE;
	tag->group_tag = h3sm.tag_groups[index];
	tag->address = h3sm.tag_addresses[index];
	return TRUE;
}

char const *h3sm_tag_name(struct h3_cache const *cache, long index)
{
	if (!mirrored(cache))
		return h3_cache_tag_name(cache, index);
	if (index < 0 || index >= h3sm.tag_count || h3sm.name_offsets[index] < 0)
		return "";
	return h3sm.names + h3sm.name_offsets[index];
}

long h3sm_find_tag(struct h3_cache const *cache, unsigned long group_tag, char const *name)
{
	long i;

	if (!mirrored(cache))
		return h3_cache_find_tag(cache, group_tag, name);
	for (i = 0; i < h3sm.tag_count; i++)
	{
		if (h3sm.tag_groups[i] == group_tag && h3sm.tag_addresses[i] &&
			(!name || (h3sm.name_offsets[i] >= 0 && !strcmp(h3sm.names + h3sm.name_offsets[i], name))))
		{
			return i;
		}
	}
	return NONE;
}

char const *h3sm_string(struct h3_cache const *cache, unsigned long string_id)
{
	long i;

	if (mirrored(cache))
	{
		for (i = 0; i < h3sm.string_count; i++)
		{
			if (h3sm.strings[i].id == string_id)
				return h3sm.string_text + h3sm.strings[i].offset;
		}
		if (h3sm.misses++ < 24)
			platform_log("h3 sound mirror: a string id it does not hold: %08lx", string_id);
		return "";
	}
	if (noting(cache))
	{
		h3sm_lock();
		for (i = 0; i < h3sm.string_id_count && h3sm.string_ids[i] != string_id; i++)
			;
		if (i == h3sm.string_id_count)
		{
			if (h3sm.string_id_count >= h3sm.string_id_capacity)
			{
				long capacity = h3sm.string_id_capacity ? 2 * h3sm.string_id_capacity : 256;
				unsigned long *grown = realloc(h3sm.string_ids, (size_t)capacity * sizeof(*grown));

				if (grown)
				{
					h3sm.string_ids = grown;
					h3sm.string_id_capacity = capacity;
				}
			}
			if (h3sm.string_id_count < h3sm.string_id_capacity)
				h3sm.string_ids[h3sm.string_id_count++] = string_id;
		}
		h3sm_unlock();
	}
	return h3_cache_string(cache, string_id);
}

int h3sm_resource_get(struct h3_cache *cache, long index, struct h3_resource *resource)
{
	/* (a level with a sound pack reads no resource of the map: the pack has the sounds) */
	if (mirrored(cache))
	{
		h3sm.misses++;
		return FALSE;
	}
	return h3_cache_resource_get(cache, index, resource);
}

static int range_compare(void const *a, void const *b)
{
	unsigned long x = ((struct h3sm_range const *)a)->start, y = ((struct h3sm_range const *)b)->start;

	return x < y ? -1 : x > y ? 1 : 0;
}

static int address_compare(void const *a, void const *b)
{
	unsigned long x = ((unsigned long const *)a)[0], y = ((unsigned long const *)b)[0];

	return x < y ? -1 : x > y ? 1 : 0;
}

/* whether group is one of the list's (four letters each, commas between) */
static boolean group_listed(char const *list, unsigned long group)
{
	char name[5];
	size_t i;

	name[0] = (char)(group >> 24);
	name[1] = (char)(group >> 16);
	name[2] = (char)(group >> 8);
	name[3] = (char)group;
	name[4] = 0;
	for (i = 0; list[i];)
	{
		if (!strncmp(list + i, name, 4) && (list[i + 4] == ',' || list[i + 4] == 0))
			return TRUE;
		while (list[i] && list[i] != ',')
			i++;
		if (list[i] == ',')
			i++;
	}
	return FALSE;
}

long h3sm_freeze(void)
{
	struct h3_cache *cache;
	char const *groups = getenv("HALO_H3_SOUND_MIRROR_GROUPS");
	unsigned long (*sorted)[2] = NULL;
	unsigned long names_size = 0, whole = 0, noted = 0, text_size = 0;
	long i, k, tags;

	if (!groups)
		groups = H3SM_GROUPS;
	h3sm_lock();
	cache = h3sm.cache;
	if (!cache || h3sm.frozen || !h3sm.virtual_base_known)
	{
		if (cache && !h3sm.frozen)
			platform_log("h3 sound mirror: not made (no block read yet: its pointers' base unknown)");
		h3sm_unlock();
		return -1;
	}
	for (i = 0; i < h3sm.range_count; i++)
		noted += h3sm.ranges[i].size;
	/* the tags' table and names */
	tags = h3_cache_tag_count(cache);
	h3sm.tag_groups = calloc((size_t)tags + 1, sizeof(unsigned long));
	h3sm.tag_addresses = calloc((size_t)tags + 1, sizeof(unsigned long));
	h3sm.name_offsets = calloc((size_t)tags + 1, sizeof(long));
	sorted = calloc((size_t)tags + 1, sizeof(*sorted));
	if (!h3sm.tag_groups || !h3sm.tag_addresses || !h3sm.name_offsets || !sorted)
		goto failed;
	for (i = 0; i < tags; i++)
		names_size += strlen(h3_cache_tag_name(cache, i)) + 1;
	if (!(h3sm.names = malloc(names_size + 1)))
		goto failed;
	names_size = 0;
	for (i = 0, k = 0; i < tags; i++)
	{
		struct h3_cache_tag t;
		char const *name = h3_cache_tag_name(cache, i);

		h3sm.name_offsets[i] = (long)names_size;
		strcpy(h3sm.names + names_size, name);
		names_size += strlen(name) + 1;
		if (h3_cache_tag_get(cache, i, &t))
		{
			h3sm.tag_groups[i] = t.group_tag;
			h3sm.tag_addresses[i] = t.address;
			if (t.address)
			{
				sorted[k][0] = t.address;
				sorted[k][1] = (unsigned long)i;
				k++;
			}
		}
	}
	h3sm.tag_count = tags;
	/* the listed groups' tags whole: from each one's address to the next tag's */
	qsort(sorted, (size_t)k, sizeof(*sorted), address_compare);
	for (i = 0; i < k; i++)
	{
		unsigned long start = sorted[i][0], end = i + 1 < k ? sorted[i + 1][0] : start + 0x1000;

		if (!group_listed(groups, h3sm.tag_groups[sorted[i][1]]))
			continue;
		if (end - start > H3SM_TAG_MOST)
			end = start + H3SM_TAG_MOST;
		note_range(start, end - start);
		whole += end - start;
	}
	h3sm.by_address = sorted;
	h3sm.by_address_count = k;
	sorted = NULL;
	/* the ranges joined, copied */
	qsort(h3sm.ranges, (size_t)h3sm.range_count, sizeof(*h3sm.ranges), range_compare);
	for (i = 0, k = 0; i < h3sm.range_count; i++)
	{
		if (k && h3sm.ranges[i].start <= h3sm.ranges[k - 1].start + h3sm.ranges[k - 1].size)
		{
			unsigned long end = h3sm.ranges[i].start + h3sm.ranges[i].size;

			if (end > h3sm.ranges[k - 1].start + h3sm.ranges[k - 1].size)
				h3sm.ranges[k - 1].size = end - h3sm.ranges[k - 1].start;
		}
		else
			h3sm.ranges[k++] = h3sm.ranges[i];
	}
	h3sm.run_count = k;
	if (!(h3sm.runs = calloc((size_t)k + 1, sizeof(*h3sm.runs))))
		goto failed;
	for (i = 0; i < k; i++)
	{
		h3sm.runs[i].start = h3sm.ranges[i].start;
		h3sm.runs[i].size = h3sm.ranges[i].size;
		h3sm.runs[i].offset = h3sm.byte_count;
		h3sm.byte_count += h3sm.ranges[i].size;
	}
	if (!(h3sm.bytes = malloc(h3sm.byte_count + 1)))
		goto failed;
	for (i = 0; i < k; i++)
	{
		/* (a run past the section's end, the last tag's guess: as much as there is) */
		if (!h3_cache_read(cache, h3sm.runs[i].start, h3sm.runs[i].size, h3sm.bytes + h3sm.runs[i].offset))
		{
			unsigned long size = h3sm.runs[i].size;

			while (size > 16 && !h3_cache_read(cache, h3sm.runs[i].start, size, h3sm.bytes + h3sm.runs[i].offset))
				size /= 2;
			h3sm.runs[i].size = size > 16 ? size : 0;
		}
	}
	/* the string ids asked */
	for (i = 0; i < h3sm.string_id_count; i++)
		text_size += strlen(h3_cache_string(cache, h3sm.string_ids[i])) + 1;
	h3sm.strings = calloc((size_t)h3sm.string_id_count + 1, sizeof(*h3sm.strings));
	h3sm.string_text = malloc(text_size + 1);
	if (!h3sm.strings || !h3sm.string_text)
		goto failed;
	text_size = 0;
	for (i = 0; i < h3sm.string_id_count; i++)
	{
		char const *text = h3_cache_string(cache, h3sm.string_ids[i]);

		h3sm.strings[i].id = h3sm.string_ids[i];
		h3sm.strings[i].offset = (long)text_size;
		strcpy(h3sm.string_text + text_size, text);
		text_size += strlen(text) + 1;
	}
	h3sm.string_count = h3sm.string_id_count;
	free(h3sm.ranges);
	h3sm.ranges = NULL;
	h3sm.range_count = h3sm.range_capacity = 0;
	h3sm.frozen = TRUE;
	h3sm.misses = 0;
	platform_log("h3 sound mirror: made: %lu KB in %ld runs (%lu KB read by the sound so far, %lu KB of whole tags of %s), "
		"%ld tags' table and %lu KB of names, %ld string ids", h3sm.byte_count / 1024, h3sm.run_count, noted / 1024, whole / 1024,
		groups, tags, names_size / 1024, h3sm.string_count);
	h3sm_unlock();
	return (long)((h3sm.byte_count + names_size + (unsigned long)tags * 12 + text_size) / 1024);
failed:
	free(sorted);
	platform_log("h3 sound mirror: not made (out of memory)");
	{
		struct h3_cache *kept = h3sm.cache;

		h3sm_forget();
		h3sm.cache = kept;
	}
	h3sm_unlock();
	return -1;
}
