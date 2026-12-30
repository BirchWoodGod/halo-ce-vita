/*
XBOX_HEAP.C

The game's heap, inside the Xbox address space.

Everything the game allocates (system_malloc is GlobalAlloc) can end up in
a structure that holds 32-bit pointers: tag data built at run time, script
values, Direct3D resource headers. So the heap lives in the Xbox address
space too (cseries/xbox_address.h), below the contiguous window: Xbox addresses
XBOX_HEAP_BASE to XBOX_HEAP_END, mapped read-write at the first allocation
and backed by the host on first touch. Windows and the consoles have no
pages backed on first touch: there the heap commits its range in large
steps as it grows (heap_commit), so that memory plus the page file need
cover only what the game uses, not the whole range.

Blocks carry a 16-byte header. Requests up to 64 KB come from power-of-two
size classes with free lists; larger ones are rounded to 64 KB and reuse
freed large blocks first fit. The game allocates mostly at start-up and map
load, so this stays simple rather than clever.

A console whose heap is a part of its window (HALO_WINDOW_TRANSLATED) has
no range to spare: there a freed large block is joined with the freed large
blocks beside it, goes back to the part never carved when it is the last,
and a request takes the smallest freed block that holds it and leaves the
rest of it free (XBOX_HEAP_JOINS_LARGE_BLOCKS). Without that a level's
scratch of 5 MB, once freed, went whole to the next request of 70 KB, and
a second level in the same run found no room. And when that heap is full
all the same - blocks that stay, taken above a level's scratch, cut the
freed room in two - a block comes from the lender, if the build has one
(xbox_heap_set_lender: Halo 2 mode's heap, a chunk of this one with room
to spare once a level is in), before the game is halted.
*/

#include "platform.h"

#ifdef HALO_64BIT

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#ifdef HALO_WINDOW_TRANSLATED
/* the window's part below the contiguous memory (xbox_address.h), committed
as the heap grows: the console has no pages backed on first touch */
#define XBOX_HEAP_BASE XBOX_WINDOW_LOW
#define XBOX_HEAP_END PLATFORM_CONTIGUOUS_BASE
#define XBOX_HEAP_COMMIT_AS_USED
#define HEAP_COMMIT_GRANULARITY 0x100000U
/* its range is a few tens of MB that every level of a run shares: freed
large blocks are joined and cut to size (the large blocks, below) */
#define XBOX_HEAP_JOINS_LARGE_BLOCKS
#else
/* (above Custom Edition maps' tag cache and the room above it, platform.h) */
#define XBOX_HEAP_BASE 0x42000000U
#define XBOX_HEAP_END 0x7f000000U
#ifdef _WIN32
/* (a read-write mapping on Windows is committed memory, charged against
memory plus the page file at once: win32_posix.c's mmap. The range is
reserved already, with the rest of the Xbox address space, xbox_memory.c) */
#define XBOX_HEAP_COMMIT_AS_USED
#define HEAP_COMMIT_GRANULARITY 0x1000000U
#endif
#endif
#define HEAP_MAGIC 0x68656170U /* 'heap' */
#define SMALL_CLASS_COUNT 13 /* 16 bytes .. 64 KB of payload */
#define LARGE_GRANULARITY 0x10000U

typedef char verify_heap_above_ce_tag_cache[PLATFORM_CE_TAG_CACHE_BASE + PLATFORM_CE_TAG_CACHE_SIZE +
	PLATFORM_CE_CONVERSION_ROOM_SIZE <= XBOX_HEAP_BASE ? 1 : -1];

#if defined(HALO_CUSTOM_EDITION) && !defined(HALO_WINDOW_TRANSLATED)
/* port: OpenSauce's maps (SPV3's) are linked to a tag cache 1.5 times Custom
Edition's, 0x40440000 to 0x426C0000, their structure BSPs at its top. With an
SPV3 install in the data folder (assets_halo/spv3) at the first allocation, the heap
starts above that and the room for the port's conversions above it, and the
part of the window past Custom Edition's own is mapped here; an OpenSauce
map asking for its memory upgrades is read with it
(port/common/modes/opensauce/game/opensauce_maps.c). On the builds that read those maps, an
OpenSauce maps folder does the same: assets_halo/os with a map in it, or an
OpenSauce mod's own (assets_halo/<pack> with its ui.yelo). Without one, nothing moves */
#include "posix.h"
#include "opensauce_maps.h"
#include "../game/game_assets.h"
#include <stdio.h>
#define OPENSAUCE_TAG_CACHE_TOP (PLATFORM_CE_TAG_CACHE_BASE + 0x02280000U)
#define OPENSAUCE_HEAP_BASE 0x42C00000U
typedef char verify_heap_above_opensauce_window[OPENSAUCE_TAG_CACHE_TOP + PLATFORM_CE_CONVERSION_ROOM_SIZE <=
	OPENSAUCE_HEAP_BASE ? 1 : -1];
const char *platform_data_root(void);
int platform_assets_folder(const char *root, const char *name, char *path, unsigned long size);
const char *config_string(const char *name);
int halo2_files_pick(const char *id, const char **set);
int halo3odst_files_picked(void);

/* whether this run starts Halo 2, Halo 3 or ODST (game.pack_menus, as
halo2_mode.c reads it; halo2_files.c, which reads no files for it). Their
memory is their own: an SPV3 or OpenSauce install beside their files maps
nothing and leaves the texture cache its standard size, whose 704 MB with
the window left Halo 3 too little contiguous memory to start its
rasterizer. A run starts one game; picking another starts the game again */
static int heap_ark_game_picked(void)
{
	return halo2_files_pick(config_string("game.pack_menus"), NULL) || halo3odst_files_picked();
}

/* whether name starts with prefix (count characters of it, all when
count < 0), in any case */
static int heap_name_starts(const char *name, const char *prefix, int count)
{
	for (; count && *prefix; prefix++, name++, count--)
	{
		char a = *name >= 'A' && *name <= 'Z' ? (char)(*name + 32) : *name;
		char b = *prefix >= 'A' && *prefix <= 'Z' ? (char)(*prefix + 32) : *prefix;

		if (a != b)
			return 0;
	}
	return count >= 0 || !*name;
}
#define HEAP_IS_SPV3(name) heap_name_starts((name), "maps_spv3", -1)

/* an OpenSauce mod's folder (one with its menus, ui.yelo) among folder's
folders: by the name the game's paths give it (maps_<pack>) into on_disk.
in_game: folder is a game's (assets_halo, game_assets.h), whose folders are
named without maps_ */
#ifdef OPENSAUCE_MAPS_MEMORY_UPGRADES
static int heap_opensauce_mod(const char *folder, int in_game, char *on_disk, size_t size)
{
	void *directory = posix_directory_open(folder);
	char name[256], old[GAME_ASSETS_NAME_LENGTH + 1];
	int found = 0;

	while (!found && directory && posix_directory_next(directory, name, sizeof(name)))
	{
		char path[1100], ui[64];

		if (in_game ? !game_assets_old_name(GAME_ASSETS_HALO, name, old) : !heap_name_starts(name, "maps_", 5))
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, name);
		if (posix_find_entry_case_insensitive(path, "ui.yelo", ui, sizeof(ui)))
		{
			snprintf(on_disk, size, "%s", in_game ? old : name);
			found = 1;
		}
	}
	if (directory)
		posix_directory_close(directory);
	return found;
}
#endif

/* the OpenSauce maps folder in the data root that has the window mapped, by
the name the game's paths give it, into on_disk: maps_spv3 (SPV3's install,
assets_halo/spv3), else maps_os or an OpenSauce mod's folder on the builds
that read their maps; FALSE if there is none */
static int heap_opensauce_folder(const char *root, char *on_disk, size_t size)
{
	char path[1100];
#ifdef OPENSAUCE_MAPS_MEMORY_UPGRADES
	void *directory;
	char name[256];
	int found = 0;
#endif

	if (platform_assets_folder(root, "maps_spv3", path, sizeof(path)))
	{
		snprintf(on_disk, size, "maps_spv3");
		return 1;
	}
#ifdef OPENSAUCE_MAPS_MEMORY_UPGRADES
	/* (maps_os with a map in it: the folder Make the folders makes, empty,
	maps nothing) */
	if (platform_assets_folder(root, OPENSAUCE_MAPS_FOLDER, path, sizeof(path)))
	{
		directory = posix_directory_open(path);
		while (!found && directory && posix_directory_next(directory, name, sizeof(name)))
		{
			size_t length = strlen(name);

			found = (length > 5 && heap_name_starts(name + length - 5, ".yelo", -1)) ||
				(length > 4 && heap_name_starts(name + length - 4, ".map", -1));
		}
		if (directory)
			posix_directory_close(directory);
		if (found)
		{
			snprintf(on_disk, size, "%s", OPENSAUCE_MAPS_FOLDER);
			return 1;
		}
	}
	if (heap_opensauce_mod(root, 0, on_disk, size))
		return 1;
	if (posix_find_entry_case_insensitive(root, GAME_ASSETS_HALO, name, sizeof(name)))
	{
		snprintf(path, sizeof(path), "%s/%s", root, name);
		return heap_opensauce_mod(path, 1, on_disk, size);
	}
	return 0;
#else
	return 0;
#endif
}
#endif
/* where the heap starts: XBOX_HEAP_BASE, or above OpenSauce's window */
static unsigned int heap_base = XBOX_HEAP_BASE;

struct heap_block
{
	unsigned long long capacity; /* payload bytes */
	unsigned int magic;
	unsigned int free;
};

struct free_node
{
	struct free_node *next;
};

static pthread_mutex_t heap_lock = PTHREAD_MUTEX_INITIALIZER;
static unsigned char *heap_next;
static unsigned char *heap_end;
/* the window the heap leaves alone (xbox_heap_reserve_window); 0: none */
static unsigned int heap_hole_address, heap_hole_size;
static struct free_node *small_free[SMALL_CLASS_COUNT];
static struct free_node *large_free;
#ifdef XBOX_HEAP_COMMIT_AS_USED
/* the end of the committed part */
static unsigned char *heap_committed;
#endif

static BOOL heap_initialize(void)
{
	void *base;

	if (heap_next)
		return TRUE;
#if defined(HALO_CUSTOM_EDITION) && !defined(HALO_WINDOW_TRANSLATED)
	{
		char on_disk[64];
		const char *root = platform_data_root();

		if (root && root[0] && !heap_ark_game_picked() && heap_opensauce_folder(root, on_disk, sizeof(on_disk)))
		{
			void *window = xbox_pointer(XBOX_HEAP_BASE);

			if (mmap(window, OPENSAUCE_HEAP_BASE - XBOX_HEAP_BASE, PROT_READ | PROT_WRITE,
				MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0) == window)
			{
				heap_base = OPENSAUCE_HEAP_BASE;
				opensauce_tag_window = 1;
				platform_log("%s: %s is in the data folder: OpenSauce's tag window 0x%08x to 0x%08x is "
					"mapped, the heap starts at 0x%08x", HEAP_IS_SPV3(on_disk) ? "SPV3" : "OpenSauce",
					on_disk, PLATFORM_CE_TAG_CACHE_BASE, OPENSAUCE_TAG_CACHE_TOP, heap_base);
			}
			else
				platform_log("%s: OpenSauce's tag window could not be mapped (%s): %s maps will not load",
					HEAP_IS_SPV3(on_disk) ? "SPV3" : "OpenSauce", strerror(errno),
					HEAP_IS_SPV3(on_disk) ? "SPV3's" : "OpenSauce's larger");
		}
	}
#endif
	base = xbox_pointer(heap_base);
#ifdef XBOX_HEAP_COMMIT_AS_USED
	heap_committed = base;
#else
	/* (no swap reserved: nearly 1 GB of address space, of which the game
	touches a small part; a machine with 1 GB of memory refuses it otherwise) */
	if (mmap(base, XBOX_HEAP_END - heap_base, PROT_READ | PROT_WRITE,
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0) != base)
	{
		platform_log("cannot commit the Xbox heap (%s): the system refused %u MB of address space (a memory "
			"limit such as ulimit -v, or vm.overcommit_memory = 2)", strerror(errno),
			(XBOX_HEAP_END - heap_base) >> 20);
		abort();
	}
#endif
	heap_next = base;
	heap_end = xbox_pointer(XBOX_HEAP_END);
	return TRUE;
}

static int small_class(size_t size)
{
	int index = 0;

	while (index < SMALL_CLASS_COUNT && ((size_t)16 << index) < size)
		index++;
	return index; /* SMALL_CLASS_COUNT: a large block */
}

static struct heap_block *block_of(void *payload)
{
	return (struct heap_block *)payload - 1;
}

#ifdef XBOX_HEAP_COMMIT_AS_USED
/* commits the heap up to end, for a block from start, in steps of
HEAP_COMMIT_GRANULARITY: the game carves a few hundred MB, mostly at start-up
and map load, so this runs a few dozen times a run, never per allocation */
static BOOL heap_commit(unsigned char *start, unsigned char *end)
{
	unsigned char *limit = heap_end;
	size_t size;

	if (end <= heap_committed)
		return TRUE;
	/* (a block past an MCC map's window, carve's step over it: the window's
	pages are the map's, committed by it, and the heap never goes back below) */
	if (heap_committed < start)
		heap_committed = start;
	/* (and short of the window, when it lies ahead) */
	if (heap_hole_size && heap_committed < (unsigned char *)xbox_pointer(heap_hole_address))
		limit = xbox_pointer(heap_hole_address);
	size = (size_t)(end - heap_committed);
	size = (size + HEAP_COMMIT_GRANULARITY - 1) & ~(size_t)(HEAP_COMMIT_GRANULARITY - 1);
	if (size > (size_t)(limit - heap_committed))
		size = (size_t)(limit - heap_committed);
	if (mmap(heap_committed, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) !=
		heap_committed)
	{
#if defined(_WIN32) && !defined(HALO_WINDOW_TRANSLATED)
		platform_log("cannot commit %u MB more of the Xbox heap, %u MB committed so far (%s): Windows has no "
			"memory left to back it, counting the page file (close other programs, or let Windows manage the "
			"page file size)", (unsigned int)(size >> 20),
			(unsigned int)((size_t)(heap_committed - (unsigned char *)xbox_pointer(heap_base)) >> 20),
			strerror(errno));
#else
		platform_log("cannot commit %u more bytes of the Xbox heap (%s)", (unsigned int)size, strerror(errno));
#endif
		return FALSE;
	}
	heap_committed += size;
	return TRUE;
}

#endif
/* (halt: a console's full heap stops the game here; without, NULL) */
static struct heap_block *carve(size_t capacity, BOOL halt)
{
	struct heap_block *block;

	/* (over an MCC map's tag window: xbox_heap_reserve_window) */
	if (heap_hole_size)
	{
		unsigned char *hole = xbox_pointer(heap_hole_address);

		if (heap_next < hole + heap_hole_size && (size_t)(hole - heap_next) < sizeof(*block) + capacity)
			heap_next = hole + heap_hole_size;
	}
	if ((size_t)(heap_end - heap_next) < sizeof(*block) + capacity)
	{
#ifdef HALO_CONSOLE_WINDOW_LOW
		if (!halt)
			return NULL;
		/* (a console whose heap is smaller than the Xbox 360's: halt here,
		saying why, rather than leave the game a NULL it takes for a
		damaged map or a data array's assert much later) */
		platform_log("the Xbox heap is full: %u KB asked for, %u KB of %u KB used (the window starts at 0x%08x, "
			"HALO_CONSOLE_WINDOW_LOW)", (unsigned int)((sizeof(*block) + capacity) >> 10),
			(unsigned int)((size_t)(heap_next - (unsigned char *)xbox_pointer(heap_base)) >> 10),
			(unsigned int)((size_t)(heap_end - (unsigned char *)xbox_pointer(heap_base)) >> 10), XBOX_WINDOW_LOW);
		abort();
#endif
		return NULL;
	}
#ifdef XBOX_HEAP_COMMIT_AS_USED
	if (!heap_commit(heap_next, heap_next + sizeof(*block) + capacity))
		return NULL;
#endif
	block = (struct heap_block *)heap_next;
	heap_next += sizeof(*block) + capacity;
	block->capacity = capacity;
	block->magic = HEAP_MAGIC;
	return block;
}

#ifdef HALO_WINDOW_TRANSLATED
/* the bytes carved from the heap so far (its high-water mark: freed blocks
are reused, not returned), for a console's memory report */
size_t xbox_heap_used(void)
{
	return heap_next ? (size_t)(heap_next - (unsigned char *)xbox_pointer(heap_base)) : 0;
}

#endif
#ifndef HALO_WINDOW_TRANSLATED
/* port: MCC maps are linked to their own tag addresses, 0x50000000 for
MCC's tools, inside the heap's range: the heap leaves that window to them
(port/common/mcc/host/mcc_memory.c), stepping over it as it grows, from the first
MCC map on for the rest of the run. FALSE when the heap has used the window
already, or another is held */
BOOL xbox_heap_reserve_window(unsigned int address, unsigned int size)
{
	BOOL result = FALSE;

	pthread_mutex_lock(&heap_lock);
	heap_initialize();
	if (heap_hole_size)
		result = heap_hole_address == address && heap_hole_size == size;
	else if (address >= heap_base && address <= XBOX_HEAP_END && size <= XBOX_HEAP_END - address &&
		heap_next <= (unsigned char *)xbox_pointer(address))
	{
		heap_hole_address = address;
		heap_hole_size = size;
		result = TRUE;
	}
	pthread_mutex_unlock(&heap_lock);
	return result;
}

#endif

#if defined(HALO_CUSTOM_EDITION) && !defined(HALO_WINDOW_TRANSLATED)
/* port: the texture cache's size (halo_port_capacity.h): the larger with
OpenSauce's tag window mapped, which the heap decides as it starts, so it is
started here if nothing has started it yet; decided once, before the cache is
made, and the same for the rest of the run */
static unsigned long heap_texture_cache_size, heap_texture_cache_standard_size;

unsigned long xbox_heap_texture_cache_size(unsigned long standard, unsigned long opensauce)
{
	if (!heap_texture_cache_size)
	{
		pthread_mutex_lock(&heap_lock);
		if (!heap_texture_cache_size)
		{
			heap_initialize();
			heap_texture_cache_standard_size = standard;
			heap_texture_cache_size = opensauce_tag_window ? opensauce : standard;
		}
		pthread_mutex_unlock(&heap_lock);
	}
	return heap_texture_cache_size;
}

/* the standard size after all, when the system would not give the larger
(physical_memory_map.c): FALSE if it was the standard already */
int xbox_heap_texture_cache_size_standard(void)
{
	if (!heap_texture_cache_size || heap_texture_cache_size == heap_texture_cache_standard_size)
		return FALSE;
	heap_texture_cache_size = heap_texture_cache_standard_size;
	return TRUE;
}
#endif

#ifdef XBOX_HEAP_JOINS_LARGE_BLOCKS
/* ---------- a console's lender: who gives a block, 16-byte aligned and
inside the window, when the heap is full (take: NULL when it has none
either), tells its blocks from the heap's (owns, asked at every free: no
lock of its own), and takes them back */
static struct xbox_heap_lender heap_lender;
static size_t heap_lent_bytes;
static unsigned int heap_lent_count;

void xbox_heap_set_lender(struct xbox_heap_lender const *lender)
{
	pthread_mutex_lock(&heap_lock);
	heap_lender = *lender;
	pthread_mutex_unlock(&heap_lock);
}

/* ---------- the large blocks of a console's heap: the freed ones listed by
address (the lock held in both) */

/* a freed large block of capacity bytes or more: the smallest there is,
cut to capacity when what is left over makes a large block of its own;
NULL when none holds it */
static struct heap_block *large_take(size_t capacity)
{
	struct free_node **link, **best = NULL;
	struct heap_block *block;

	for (link = &large_free; *link; link = &(*link)->next)
	{
		if (block_of(*link)->capacity >= capacity && (!best || block_of(*link)->capacity < block_of(*best)->capacity))
			best = link;
	}
	if (!best)
		return NULL;
	block = block_of(*best);
	if (block->capacity - capacity >= sizeof(*block) + 2 * LARGE_GRANULARITY)
	{
		struct heap_block *rest = (struct heap_block *)((unsigned char *)(block + 1) + capacity);
		struct free_node *node = (struct free_node *)(rest + 1);

		rest->capacity = block->capacity - capacity - sizeof(*rest);
		rest->magic = HEAP_MAGIC;
		rest->free = TRUE;
		block->capacity = capacity;
		/* (the rest takes the block's place in the list: the same place by address) */
		node->next = (*best)->next;
		*best = node;
	}
	else
		*best = (*best)->next;
	return block;
}

/* a large block freed: listed by its address, joined with the freed large
block that ends where it starts and the one that starts where it ends; the
last block of the carved part goes back to the part never carved */
static void large_give(struct heap_block *block)
{
	struct free_node **link, *node = (struct free_node *)(block + 1);
	struct heap_block *before = NULL;

	for (link = &large_free; *link && *link < node; link = &(*link)->next)
		before = block_of(*link);
	node->next = *link;
	*link = node;
	if (node->next && (unsigned char *)(block + 1) + block->capacity == (unsigned char *)block_of(node->next))
	{
		struct heap_block *after = block_of(node->next);

		block->capacity += sizeof(*after) + after->capacity;
		node->next = node->next->next;
		after->magic = 0;
	}
	if (before && (unsigned char *)(before + 1) + before->capacity == (unsigned char *)block)
	{
		before->capacity += sizeof(*block) + block->capacity;
		((struct free_node *)(before + 1))->next = node->next;
		block->magic = 0;
		block = before;
	}
	if ((unsigned char *)(block + 1) + block->capacity == heap_next)
	{
		/* (the last of the list, by address) */
		for (link = &large_free; *link != (struct free_node *)(block + 1); link = &(*link)->next)
			;
		*link = NULL;
		block->magic = 0;
		heap_next = (unsigned char *)block;
	}
}

#endif
static void *heap_allocate(size_t size, BOOL zero, BOOL halt, void *asker);

#ifdef HALO_CONSOLE_WINDOW_LOW
/* (debug, HALO_HEAP_LOG=n) the bytes from which a block is logged as it is taken and freed; 0: none */
static long heap_log_from(void)
{
	static long log_from = -1;

	if (log_from < 0)
		log_from = getenv("HALO_HEAP_LOG") ? atol(getenv("HALO_HEAP_LOG")) * 1024 : 0;
	return log_from;
}
#endif

void *xbox_heap_allocate(size_t size, BOOL zero)
{
	return heap_allocate(size, zero, TRUE, __builtin_return_address(0));
}

/* (port: Halo 2 mode's units' heap on a console, h2_host_compat.c) a block,
or NULL when the heap has no room for it: never a halt */
void *xbox_heap_try_allocate(size_t size)
{
	return heap_allocate(size, FALSE, FALSE, __builtin_return_address(0));
}

/* (whether the carve halts a console whose heap is full: not while a lender may still answer) */
#ifdef XBOX_HEAP_JOINS_LARGE_BLOCKS
#define HEAP_HALTS(halt) ((halt) && !heap_lender.take)
#else
#define HEAP_HALTS(halt) (halt)
#endif

static void *heap_allocate(size_t size, BOOL zero, BOOL halt, void *asker)
{
	struct heap_block *block = NULL;
	int index = small_class(size ? size : 1);

	pthread_mutex_lock(&heap_lock);
	if (heap_initialize())
	{
		if (index < SMALL_CLASS_COUNT)
		{
			if (small_free[index])
			{
				block = block_of(small_free[index]);
				small_free[index] = small_free[index]->next;
			}
			else
			{
				block = carve((size_t)16 << index, HEAP_HALTS(halt));
			}
		}
		else
		{
			size_t capacity = (size + LARGE_GRANULARITY - 1) & ~(size_t)(LARGE_GRANULARITY - 1);
#ifdef XBOX_HEAP_JOINS_LARGE_BLOCKS

			block = large_take(capacity);
#else
			struct free_node **link;

			for (link = &large_free; *link; link = &(*link)->next)
			{
				if (block_of(*link)->capacity >= capacity)
				{
					block = block_of(*link);
					*link = (*link)->next;
					break;
				}
			}
#endif
			if (!block)
				block = carve(capacity, HEAP_HALTS(halt));
		}
	}
	if (block)
		block->free = FALSE;
	pthread_mutex_unlock(&heap_lock);
#ifdef XBOX_HEAP_JOINS_LARGE_BLOCKS
	if (!block && halt && heap_lender.take)
	{
		void *lent = heap_lender.take(size ? size : 1);
		static int told;

		if (!lent)
		{
			platform_log("the Xbox heap is full and its lender has no room either: %u KB asked for, %u KB of %u KB used",
				(unsigned int)(size >> 10), (unsigned int)(xbox_heap_used() >> 10),
				(unsigned int)((size_t)(heap_end - (unsigned char *)xbox_pointer(heap_base)) >> 10));
			abort();
		}
		pthread_mutex_lock(&heap_lock);
		heap_lent_bytes += heap_lender.size(lent);
		heap_lent_count++;
		pthread_mutex_unlock(&heap_lock);
		if (!told || (heap_log_from() > 0 && size >= (size_t)heap_log_from()))
			platform_log("Xbox heap: %lu KB for %p at %p from the lender (the heap is full: %lu KB carved)%s",
				(unsigned long)(size >> 10), asker, lent, (unsigned long)(xbox_heap_used() >> 10),
				told ? "" : "; the later ones are not said");
		told = 1;
		if (zero)
			memset(lent, 0, size);
		return lent;
	}
#endif
	if (!block)
	{
		if (halt)
			platform_log("Xbox heap exhausted (%lu bytes requested)", (unsigned long)size);
		return NULL;
	}
#ifdef HALO_CONSOLE_WINDOW_LOW
	/* (HALO_HEAP_LOG=n: each block of n KB or more, and who asked) */
	if (heap_log_from() > 0 && size >= (size_t)heap_log_from())
		platform_log("Xbox heap: %lu KB for %p at %p (%lu KB carved)", (unsigned long)(size >> 10), asker, (void *)(block + 1),
			(unsigned long)((size_t)(heap_next - (unsigned char *)xbox_pointer(heap_base)) >> 10));
#endif
	if (zero)
		memset(block + 1, 0, size);
	return block + 1;
}

void xbox_heap_free(void *pointer)
{
	struct heap_block *block;
	struct free_node *node = pointer;
	size_t freed;
	int index;

	if (!pointer)
		return;
#ifdef XBOX_HEAP_JOINS_LARGE_BLOCKS
	if (heap_lender.owns && heap_lender.owns(pointer))
	{
		pthread_mutex_lock(&heap_lock);
		heap_lent_bytes -= heap_lender.size(pointer);
		heap_lent_count--;
		pthread_mutex_unlock(&heap_lock);
		heap_lender.give(pointer);
		return;
	}
#endif
	block = block_of(pointer);
	/* (checked under the lock: two threads freeing the same block would
	both see it in use, and list it twice) */
	pthread_mutex_lock(&heap_lock);
	if (block->magic != HEAP_MAGIC || block->free)
	{
		pthread_mutex_unlock(&heap_lock);
		platform_log("Xbox heap: bad free of %p", pointer);
		return;
	}
	index = small_class(block->capacity);
	freed = (size_t)block->capacity;
	block->free = TRUE;
	if (index < SMALL_CLASS_COUNT && block->capacity == ((size_t)16 << index))
	{
		node->next = small_free[index];
		small_free[index] = node;
	}
	else
	{
#ifdef XBOX_HEAP_JOINS_LARGE_BLOCKS
		large_give(block);
#else
		node->next = large_free;
		large_free = node;
#endif
	}
	pthread_mutex_unlock(&heap_lock);
#ifdef HALO_CONSOLE_WINDOW_LOW
	if (heap_log_from() > 0 && freed >= (size_t)heap_log_from())
		platform_log("Xbox heap: %lu KB freed at %p", (unsigned long)(freed >> 10), pointer);
#else
	(void)freed;
#endif
}

size_t xbox_heap_capacity(void *pointer)
{
#ifdef XBOX_HEAP_JOINS_LARGE_BLOCKS
	if (pointer && heap_lender.owns && heap_lender.owns(pointer))
		return heap_lender.size(pointer);
#endif
	return pointer ? (size_t)block_of(pointer)->capacity : 0;
}

#ifdef HALO_CONSOLE_WINDOW_LOW
/* (debug, HALO_HEAP_LEDGER=n) the heap's state in one line, for a ledger of
what each level leaves behind: the bytes carved and the room never carved,
the bytes in blocks in use, and the freed blocks waiting on the lists (the
small classes' and the large ones, with the largest). detail 2: the freed
large blocks one by one and the lines of the game that hold the most (a
block the game's debug_malloc asked for names its file and line 16 bytes
in, after GlobalAlloc's header). what: the moment, as the log names it */
void xbox_heap_ledger(char const *what, int detail)
{
	enum { HOLDERS = 384, LISTED = 24, DEBUG_ALLOCATED = 0x2D2D2D3E };
	struct debug_header
	{
		unsigned long signature;
		void *next, *previous;
		unsigned long size;
		const char *file;
		long line;
	};
	static struct
	{
		const char *file;
		long line;
		size_t bytes;
		unsigned int count;
	} holders[HOLDERS];
	unsigned char *at, *base;
	size_t used = 0, small_free_bytes = 0, large_free_bytes = 0, largest_free = 0, other = 0;
	unsigned int used_count = 0, small_free_count = 0, large_free_count = 0, holder_count = 0, n, listed;

	pthread_mutex_lock(&heap_lock);
	if (!heap_next)
	{
		pthread_mutex_unlock(&heap_lock);
		return;
	}
	base = xbox_pointer(heap_base);
	if (detail >= 2)
		memset(holders, 0, sizeof(holders));
	for (at = base; at < heap_next; )
	{
		struct heap_block *block = (struct heap_block *)at;
		size_t capacity = (size_t)block->capacity;

		if (block->magic != HEAP_MAGIC)
		{
			platform_log("heap ledger (%s): a block without the heap's mark at %p: the walk ends", what, (void *)at);
			break;
		}
		if (!block->free)
		{
			struct debug_header const *header = (struct debug_header const *)(at + sizeof(*block) + 16);

			used += capacity;
			used_count++;
			if (detail >= 2)
			{
				const char *file = NULL;
				long line = 0;

				if (capacity >= 16 + sizeof(*header) && header->signature == DEBUG_ALLOCATED)
				{
					file = header->file;
					line = header->line;
				}
				else
					other += capacity;
				for (n = 0; n < holder_count && (holders[n].file != file || holders[n].line != line); n++)
					;
				if (n < HOLDERS)
				{
					if (n == holder_count)
					{
						holders[n].file = file;
						holders[n].line = line;
						holder_count++;
					}
					holders[n].bytes += capacity;
					holders[n].count++;
				}
			}
		}
		else if (small_class(capacity) < SMALL_CLASS_COUNT && capacity == ((size_t)16 << small_class(capacity)))
		{
			small_free_bytes += capacity;
			small_free_count++;
		}
		else
		{
			large_free_bytes += capacity;
			large_free_count++;
			if (capacity > largest_free)
				largest_free = capacity;
			if (detail >= 2)
				platform_log("heap ledger (%s): a freed block of %lu KB at 0x%08x", what, (unsigned long)(capacity >> 10),
					(unsigned int)(heap_base + (size_t)(at - base)));
		}
		at += sizeof(*block) + capacity;
	}
	platform_log("heap ledger (%s): the game's heap: %lu KB carved of %lu KB (%lu KB never carved); in use %lu KB in %u "
		"blocks; freed and waiting: %lu KB in %u large blocks (the largest %lu KB), %lu KB in %u small ones; from the "
		"lender %lu KB in %u blocks", what,
		(unsigned long)((size_t)(heap_next - base) >> 10), (unsigned long)((size_t)(heap_end - base) >> 10),
		(unsigned long)((size_t)(heap_end - heap_next) >> 10), (unsigned long)(used >> 10), used_count,
		(unsigned long)(large_free_bytes >> 10), large_free_count, (unsigned long)(largest_free >> 10),
		(unsigned long)(small_free_bytes >> 10), small_free_count,
#ifdef XBOX_HEAP_JOINS_LARGE_BLOCKS
		(unsigned long)(heap_lent_bytes >> 10), heap_lent_count);
#else
		0UL, 0U);
#endif
	if (detail >= 2)
	{
		for (listed = 0; listed < LISTED; listed++)
		{
			unsigned int best = 0;

			for (n = 1; n < holder_count; n++)
				if (holders[n].bytes > holders[best].bytes)
					best = n;
			if (!holder_count || !holders[best].bytes)
				break;
			platform_log("heap ledger (%s): %lu KB in %u blocks for %s:%ld", what, (unsigned long)(holders[best].bytes >> 10),
				holders[best].count, holders[best].file ? holders[best].file : "(not the game's malloc)", holders[best].line);
			holders[best].bytes = 0;
		}
	}
	pthread_mutex_unlock(&heap_lock);
}
#endif

#endif /* HALO_64BIT */
