/*
XBOX_MEMORY.C

#ifdef HALO_64BIT
The Xbox address space, Xbox contiguous memory (XPhysicalAlloc) and page
protection for the modern 64-bit build.
#else
Xbox contiguous memory (XPhysicalAlloc) and page protection for the Linux
build.
#endif

#ifdef HALO_64BIT
At start-up the layer reserves 4 GB at XBOX_ADDRESS_SPACE_BASE
(xbox_address.h; on Android, wherever the system has room), so Xbox address X is host address base + X. On the
Xbox, physical memory at address P is visible at virtual address
0x80000000 + P; the game asks for its game state and tag cache at fixed
#else
On the Xbox, physical memory at address P is visible at virtual address
0x80000000 + P. The game asks for its game state and tag cache at fixed
#endif
addresses that way (physical_memory_map.c), and Direct3D resources carry
#ifdef HALO_64BIT
physical addresses in their Data fields. That contiguous window is committed
read-write up front and handed out in 4 KB Xbox pages: placed requests at
exactly the address asked for, the rest top-down as the Xbox kernel does.

Host pages may be larger than the Xbox's (16 KB on Apple silicon), so page
protection is applied to the host pages a range covers completely, and a
freshly allocated block is remapped where it covers host pages completely
and cleared where it shares them.
#else
physical addresses in their Data fields. A 32-bit Linux process on a 64-bit
kernel owns the whole 4 GB address space, so the layer reserves the same
virtual window at start-up and allocates page-granular blocks inside it:
placed requests at exactly the address asked for, the rest top-down as the
Xbox kernel does.
#endif
*/

#include "platform.h"

/* (Linux 4.17's; glibc before 2.28 has no name for it, and an older kernel
takes the address as a hint, which every caller here checks it got) */
#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif

#include <errno.h>
#ifdef HALO_ANDROID
#include <stdio.h>
#endif
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#if defined(_WIN32) && !defined(HALO_64BIT) && !defined(HALO_SERVER)
#include <stdlib.h>
#include <SDL3/SDL.h>

#ifdef HALO_WINDOW_REBASE
/* what the player is told where the window fits nowhere (Chupathingy32's
Windows build: below) */
#define XBOX_MEMORY_NO_ROOM "Chupathingy can't start. Windows has no room for its memory. " \
	"Restart your PC and try again."
#else
/* what a 32-bit Windows is told, where the window can't be reserved, and
where to get the build that runs there */
#define XBOX_MEMORY_CHUPATHINGY32 "github.com/ChupathingyCE/chupathingy32/releases"
#define XBOX_MEMORY_NEEDS_64_BIT "This build needs 64-bit Windows. For a 32-bit PC, get Chupathingy32: " \
	XBOX_MEMORY_CHUPATHINGY32
#endif
#endif

#if defined(_WIN32) && defined(HALO_WINDOW_REBASE)
/* Chupathingy32's Windows build (configure.py --window-rebase). 32-bit
Windows keeps 0x80000000 up for itself (unless it was started with
IncreaseUserVA), so the window is wherever it fits: at its linked address
where there is room (64-bit Windows gives this large-address-aware program
the whole 4 GB), and else at the first other whole number of its size that
is free, from the bottom (the executable and the heaps are below
0x20000000, the system's libraries near the top of the lower 2 GB). A base
that would cover Custom Edition maps' tag cache (0x40440000, platform.h)
is tried last: those maps would not load there, the Xbox's still would.
The base is at least the window's size, as PLATFORM_PHYSICAL_TO_VIRTUAL
needs, and the window ends below 4 GB, so that its end is a 32-bit
address. Returns the reservation, or MAP_FAILED. */
static void *window_reserve_anywhere(void)
{
	unsigned long long size = PLATFORM_CONTIGUOUS_SIZE;
	int pass;

	for (pass = 0; pass < 2; pass++)
	{
		unsigned long long base;

		for (base = size; base + size < 0x100000000ULL; base += size)
		{
			int covers_ce_cache = base < PLATFORM_CE_TAG_CACHE_BASE + PLATFORM_CE_TAG_CACHE_SIZE +
				PLATFORM_CE_CONVERSION_ROOM_SIZE && PLATFORM_CE_TAG_CACHE_BASE < base + size;
			void *result;

			if (base == XBOX_WINDOW_LINKED_BASE || covers_ce_cache != pass)
				continue;
			result = mmap((void *)(uintptr_t)base, (size_t)size, PROT_NONE,
				MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
			if (result == (void *)(uintptr_t)base)
			{
				platform_contiguous_base = (unsigned long)base;
				return result;
			}
			if (result != MAP_FAILED)
				munmap(result, (size_t)size);
		}
	}
	return MAP_FAILED;
}
#endif

#ifdef HALO_64BIT
#define PAGE_SIZE_BYTES 0x1000U
#else
#define PAGE_SIZE_BYTES 0x1000UL
#endif
#define CONTIGUOUS_PAGE_COUNT (PLATFORM_CONTIGUOUS_SIZE / PAGE_SIZE_BYTES)

/* per page: 0 free, otherwise the protection of the block (PAGE_*); the
first page of a block also records the block length. As many as the largest
window has (platform.h); CONTIGUOUS_PAGE_COUNT is this one's */
static DWORD page_protection[PLATFORM_CONTIGUOUS_MAXIMUM / PAGE_SIZE_BYTES];
static unsigned long block_page_count[PLATFORM_CONTIGUOUS_MAXIMUM / PAGE_SIZE_BYTES];
#if defined(HALO_VITA_CONSOLE)
/* (the Vita's contiguous room, for its memory reports: the lowest page a
block placed top-down has ever taken - what a larger tag cache and the game
state above it may grow into -, the pages in use and the most in use) */
static unsigned long contiguous_lowest_any = (unsigned long)-1;
static unsigned long contiguous_pages_in_use, contiguous_pages_most;
#endif
static BOOL arena_reserved = FALSE;
static pthread_mutex_t arena_lock = PTHREAD_MUTEX_INITIALIZER;
#ifdef HALO_CUSTOM_EDITION
int platform_ce_tag_cache_ready = FALSE;
unsigned int platform_ce_conversion_room = 0;
#endif
#ifdef HALO_WINDOW_REBASE
/* where the window is and how large (cseries/xbox_address.h): the linked
address until the guest's runtime is told the host's, before any
constructor runs (port/android/guest/runtime/guest_start.c), or the Linux
build reads HALO_WINDOW_BASE (below) */
unsigned long platform_contiguous_base = 0x80000000UL;
unsigned long platform_contiguous_size = PLATFORM_CONTIGUOUS_MINIMUM;
#endif
#ifdef HALO_64BIT

unsigned int platform_host_page_size = PAGE_SIZE_BYTES;
#endif
#if defined(HALO_64BIT) && defined(HALO_ANDROID)
/* where the Xbox address space is (xbox_address.h) */
unsigned long long xbox_address_space_base;
/* why the Xbox address space could not be reserved, or empty: an Android
app's library is loaded into a process the system has laid out already,
and the app tells the player (port/android/native64/android64_main.c) */
char platform_xbox_address_space_error[160];
#endif

static int protection_to_host(DWORD protect)
{
	switch (protect & 0xff)
	{
	case PAGE_NOACCESS: return PROT_NONE;
	case PAGE_READONLY: return PROT_READ;
	case PAGE_EXECUTE: return PROT_EXEC;
	case PAGE_EXECUTE_READ: return PROT_READ | PROT_EXEC;
	case PAGE_EXECUTE_READWRITE: return PROT_READ | PROT_WRITE | PROT_EXEC;
	default: return PROT_READ | PROT_WRITE;
	}
}

/* Reserve the window before anything else can map into it. */
#ifdef HALO_WINDOW_TRANSLATED
/* (the console's window is wherever it has room: platform.h) */
__attribute__((constructor(101)))
static void xbox_address_space_reserve(void)
{
	void *window;

	if (arena_reserved)
		return;
	window = platform_xbox_window_reserve(XBOX_WINDOW_SIZE);
	if (!window)
	{
		platform_log("cannot reserve the Xbox window (%u MB)", (unsigned int)(XBOX_WINDOW_SIZE >> 20));
		abort();
	}
	xbox_address_space_base = (unsigned int)(uintptr_t)window - XBOX_WINDOW_LOW;
	if (mmap(xbox_pointer(PLATFORM_CONTIGUOUS_BASE), PLATFORM_CONTIGUOUS_SIZE, PROT_READ | PROT_WRITE,
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) != xbox_pointer(PLATFORM_CONTIGUOUS_BASE))
	{
		platform_log("cannot commit the Xbox contiguous memory window (%s)", strerror(errno));
		abort();
	}
	platform_log("Xbox window: Xbox addresses 0x%08x to 0x%08x at host 0x%08x (contiguous memory committed: %u MB)",
		XBOX_WINDOW_LOW, XBOX_WINDOW_HIGH, (unsigned int)(uintptr_t)window,
		(unsigned int)(PLATFORM_CONTIGUOUS_SIZE >> 20));
#ifdef HALO_CONSOLE_WINDOW_LOW
	/* (a console's smaller window: its heap's room, for the reports) */
	platform_log("Xbox window: %u MB from 0x%08x (HALO_CONSOLE_WINDOW_LOW), the game's heap 0x%08x to 0x%08x (%u MB, "
		"committed as it grows)", (unsigned int)(XBOX_WINDOW_SIZE >> 20), XBOX_WINDOW_LOW, XBOX_WINDOW_LOW,
		(unsigned int)PLATFORM_CONTIGUOUS_BASE, (unsigned int)((PLATFORM_CONTIGUOUS_BASE - XBOX_WINDOW_LOW) >> 20));
#endif
	arena_reserved = TRUE;
}

void xbox_address_out_of_range(void const *pointer)
{
	platform_log("pointer %p is outside the Xbox window and has no Xbox address (asked from %p)", pointer,
		__builtin_return_address(0));
	abort();
}

#ifdef HALO_HALO2
/* (port, Halo 2 mode: cseries/xbox_address.h) the blocks a made level's
geometry apart from the tag cache is in: each one's Xbox addresses (from
XBOX_GEOMETRY_LOW up), its host memory and its size; a slot with no size is
none. Set by the level's load and cleared as it goes (h2_level.c) */
enum { XBOX_GEOMETRY_RANGES = 2 };
static struct
{
	unsigned int link;
	uintptr_t host;
	unsigned long size;
} xbox_geometry_ranges[XBOX_GEOMETRY_RANGES];

void xbox_geometry_range_set(int slot, unsigned int link, void *host, unsigned long size)
{
	if (slot < 0 || slot >= XBOX_GEOMETRY_RANGES)
		return;
	xbox_geometry_ranges[slot].size = 0;
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	xbox_geometry_ranges[slot].link = link;
	xbox_geometry_ranges[slot].host = (uintptr_t)host;
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	xbox_geometry_ranges[slot].size = host && link - XBOX_GEOMETRY_LOW < XBOX_GEOMETRY_SIZE ? size : 0;
}

void *xbox_geometry_pointer(unsigned int address)
{
	int k;

	for (k = 0; k < XBOX_GEOMETRY_RANGES; k++)
	{
		if (address - xbox_geometry_ranges[k].link < xbox_geometry_ranges[k].size)
			return (void *)(xbox_geometry_ranges[k].host + (address - xbox_geometry_ranges[k].link));
	}
	/* (none there: as any other address past the window) */
	return (void *)(uintptr_t)(xbox_address_space_base + address);
}

unsigned int xbox_geometry_address(void const *pointer)
{
	uintptr_t at = (uintptr_t)pointer;
	int k;

	for (k = 0; k < XBOX_GEOMETRY_RANGES; k++)
	{
		if (at - xbox_geometry_ranges[k].host < xbox_geometry_ranges[k].size)
			return xbox_geometry_ranges[k].link + (unsigned int)(at - xbox_geometry_ranges[k].host);
	}
	return 0;
}
#endif

#else
__attribute__((constructor(101)))
#ifdef HALO_64BIT
static void xbox_address_space_reserve(void)
#else
static void contiguous_arena_reserve(void)
#endif
{
#ifdef HALO_64BIT
	void *wanted = (void *)XBOX_ADDRESS_SPACE_BASE;
	void *result;
	long host_page_size = sysconf(_SC_PAGESIZE);
#else
#if defined(HALO_WINDOW_REBASE) && !defined(HALO_ANDROID)
	/* the Linux build's test of a moved window: HALO_WINDOW_BASE, in hex,
	on a whole number of the window's size; unset, the linked address (on
	Windows, wherever it fits: window_reserve_anywhere; set, there and
	nowhere else, to test a moved window on a 64-bit Windows) */
	const char *setting = getenv("HALO_WINDOW_BASE");
#ifdef _WIN32
	BOOL window_base_forced = FALSE;
#endif

	if (setting && *setting)
	{
		unsigned long base = strtoul(setting, NULL, 16);

		if (base && !(base % PLATFORM_CONTIGUOUS_SIZE) && base <= 0xffffffffUL - PLATFORM_CONTIGUOUS_SIZE + 1)
		{
			platform_contiguous_base = base;
#ifdef _WIN32
			window_base_forced = TRUE;
#endif
		}
		else
			platform_log("HALO_WINDOW_BASE=%s is not a multiple of %#lx: the window stays at %#lx", setting,
				(unsigned long)PLATFORM_CONTIGUOUS_SIZE, platform_contiguous_base);
	}
#endif
#ifdef HALO_WINDOW_REBASE
	if (platform_contiguous_size < PLATFORM_CONTIGUOUS_MINIMUM)
	{
		platform_log("the host's window is %lu MB at %#lx; this build needs %lu MB", platform_contiguous_size >> 20,
			platform_contiguous_base, (unsigned long)PLATFORM_CONTIGUOUS_MINIMUM >> 20);
		abort();
	}
	/* (a larger window than the tables are for: the rest goes unused) */
	if (platform_contiguous_size > PLATFORM_CONTIGUOUS_MAXIMUM)
	{
		platform_log("the host's window is %lu MB; this build uses %lu MB of it", platform_contiguous_size >> 20,
			(unsigned long)PLATFORM_CONTIGUOUS_MAXIMUM >> 20);
		platform_contiguous_size = PLATFORM_CONTIGUOUS_MAXIMUM;
	}
	platform_log("contiguous window at %08lx, %lu MB", platform_contiguous_base, platform_contiguous_size >> 20);
#endif
	void *wanted = (void *)PLATFORM_CONTIGUOUS_BASE;
	void *result = mmap(wanted, PLATFORM_CONTIGUOUS_SIZE, PROT_NONE,
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
#if defined(_WIN32) && defined(HALO_WINDOW_REBASE)
	if (result != wanted && !window_base_forced)
	{
		if (result != MAP_FAILED)
			munmap(result, PLATFORM_CONTIGUOUS_SIZE);
		platform_log("no room for the window at %08lx: looking for another place", platform_contiguous_base);
		result = window_reserve_anywhere();
		if (result != MAP_FAILED)
		{
			wanted = result;
			platform_log("contiguous window at %08lx, %lu MB", platform_contiguous_base,
				platform_contiguous_size >> 20);
		}
	}
	/* The linked addresses, which xbox_pointer moves into the window
	wherever it is (cseries/xbox_address.h): kept free where the system lets
	a program have them (64-bit Windows; 32-bit Windows keeps them for
	itself), so that no pointer of the host's is ever one of them */
	if (result == wanted && platform_contiguous_base != XBOX_WINDOW_LINKED_BASE)
	{
		void *guard = mmap((void *)XBOX_WINDOW_LINKED_BASE, XBOX_WINDOW_LINKED_SIZE, PROT_NONE,
			MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);

		if (guard == (void *)XBOX_WINDOW_LINKED_BASE)
			platform_log("the window's linked addresses (%08lx, %lu MB) kept free", XBOX_WINDOW_LINKED_BASE,
				XBOX_WINDOW_LINKED_SIZE >> 20);
		else if (guard != MAP_FAILED)
			munmap(guard, XBOX_WINDOW_LINKED_SIZE);
	}
#endif
#endif

#ifdef HALO_64BIT
	if (host_page_size > 0)
		platform_host_page_size = (unsigned int)host_page_size;
#ifdef HALO_IOS
	/* iOS gives an app without the extended virtual addressing entitlement
	(a paid developer account's) about 6 GB in one reservation, too little
	for the 8 GB below. So 4 GB is asked for at each 4 GB-aligned address
	from 8 GB up, as a hint the system takes where there is room, and else
	taken wherever it comes: the conversions (xbox_address.h) add and
	subtract the base, which need not be aligned */
	{
		uintptr_t hint;

		result = MAP_FAILED;
		for (hint = 2 * XBOX_ADDRESS_SPACE_SIZE; hint <= 64 * XBOX_ADDRESS_SPACE_SIZE; hint += XBOX_ADDRESS_SPACE_SIZE)
		{
			result = mmap((void *)hint, XBOX_ADDRESS_SPACE_SIZE, PROT_NONE,
				MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
			if (result == (void *)hint || result == MAP_FAILED)
				break;
			munmap(result, XBOX_ADDRESS_SPACE_SIZE);
			result = MAP_FAILED;
		}
		if (result == MAP_FAILED)
			result = mmap(NULL, XBOX_ADDRESS_SPACE_SIZE, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
		/* (the entry point logs where it is: the log is not open yet) */
		if (result != MAP_FAILED)
		{
			xbox_address_space_base = (uintptr_t)result;
			wanted = result;
		}
	}
#elif defined(HALO_ANDROID)
	/* anywhere the system has room (xbox_address.h): twice the size,
	of which the 4 GB-aligned part is kept, so that Xbox address X is host
	address base + X with X in the low 32 bits, as at the desktop's fixed
	addresses */
	result = mmap(NULL, 2 * XBOX_ADDRESS_SPACE_SIZE, PROT_NONE,
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	if (result != MAP_FAILED)
	{
		uintptr_t start = (uintptr_t)result;
		uintptr_t end = start + 2 * XBOX_ADDRESS_SPACE_SIZE;
		uintptr_t base = (start + XBOX_ADDRESS_SPACE_SIZE - 1) & ~(uintptr_t)(XBOX_ADDRESS_SPACE_SIZE - 1);

		if (base > start)
			munmap(result, base - start);
		if (base + XBOX_ADDRESS_SPACE_SIZE < end)
			munmap((void *)(base + XBOX_ADDRESS_SPACE_SIZE), end - (base + XBOX_ADDRESS_SPACE_SIZE));
		xbox_address_space_base = base;
		wanted = result = (void *)base;
	}
#else
	result = mmap(wanted, XBOX_ADDRESS_SPACE_SIZE, PROT_NONE,
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
#endif
	if (result != wanted)
#else
	if (result == wanted)
	{
		arena_reserved = TRUE;
	}
	else
#endif
	{
#ifdef HALO_64BIT
		const char *reason = result == MAP_FAILED ? strerror(errno) :
			"the system put it elsewhere: its address space is smaller than this build needs";

		if (result != MAP_FAILED)
			munmap(result, XBOX_ADDRESS_SPACE_SIZE);
		platform_log("cannot reserve the Xbox address space at %p (%s)", wanted, reason);
#ifdef HALO_ANDROID
		snprintf(platform_xbox_address_space_error, sizeof(platform_xbox_address_space_error), "%s", reason);
		return;
#else
		abort();
#endif
#else
		if (result != MAP_FAILED)
			munmap(result, PLATFORM_CONTIGUOUS_SIZE);
		platform_log("cannot reserve the Xbox contiguous memory window at %p (%s)",
			wanted, strerror(errno));
#if defined(_WIN32) && !defined(HALO_SERVER) && defined(HALO_WINDOW_REBASE)
		/* (nowhere in the address space: the system's libraries or another
		program's hooks are spread over it) */
		platform_log("%s", XBOX_MEMORY_NO_ROOM);
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Chupathingy", XBOX_MEMORY_NO_ROOM, NULL);
		exit(EXIT_FAILURE);
#elif defined(_WIN32) && !defined(HALO_SERVER)
		/* (32-bit Windows gives a program 2 GB, all below the window: the
		game would only run out of memory as it starts) */
		{
			/* (SDL_OpenURL itself: platform_open_url leaves the page for the
			main loop, which never runs past here) */
			static const SDL_MessageBoxButtonData buttons[] =
			{
				{ SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Quit" },
				{ SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Open page" },
			};
			SDL_MessageBoxData box = { SDL_MESSAGEBOX_ERROR, NULL, "Chupathingy", XBOX_MEMORY_NEEDS_64_BIT,
				SDL_arraysize(buttons), buttons, NULL };
			int answer = 0;

			platform_log("%s", XBOX_MEMORY_NEEDS_64_BIT);
			if (SDL_ShowMessageBox(&box, &answer) && answer == 1 && !SDL_OpenURL("https://" XBOX_MEMORY_CHUPATHINGY32))
				platform_log("could not open the web browser: %s", SDL_GetError());
		}
		exit(EXIT_FAILURE);
#endif
#endif
	}
#if defined(HALO_CUSTOM_EDITION) && !defined(HALO_64BIT)
	/* Custom Edition maps' tag cache (platform.h). Xbox addresses are host
	addresses here, so it is the host's 0x40440000 to 0x41b40000, which a
	32-bit process leaves free: the executable is linked at 0x08048000, its
	break heap grows up from just past it, and the libraries, mmap'd blocks
	and the stack are at the top below 0xc0000000 or 0xffffffff, growing
	down. Taken here, before anything else is mapped, never in place of a
	mapping (MAP_FIXED_NOREPLACE); backed on first touch. With the room
	above it if that is free too, else without */
	result = mmap((void *)PLATFORM_CE_TAG_CACHE_BASE, PLATFORM_CE_TAG_CACHE_SIZE + PLATFORM_CE_CONVERSION_ROOM_SIZE,
		PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
	if (result == (void *)PLATFORM_CE_TAG_CACHE_BASE)
	{
		platform_ce_conversion_room = PLATFORM_CE_CONVERSION_ROOM_SIZE;
	}
	else
	{
		if (result != MAP_FAILED)
			munmap(result, PLATFORM_CE_TAG_CACHE_SIZE + PLATFORM_CE_CONVERSION_ROOM_SIZE);
		result = mmap((void *)PLATFORM_CE_TAG_CACHE_BASE, PLATFORM_CE_TAG_CACHE_SIZE, PROT_READ | PROT_WRITE,
			MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
	}
	if (result != (void *)PLATFORM_CE_TAG_CACHE_BASE)
	{
		if (result != MAP_FAILED)
			munmap(result, PLATFORM_CE_TAG_CACHE_SIZE);
		platform_log("cannot reserve Custom Edition maps' tag cache at %p (%s): they will not load",
			(void *)PLATFORM_CE_TAG_CACHE_BASE, strerror(errno));
	}
	else
	{
		platform_ce_tag_cache_ready = TRUE;
	}
#endif
#ifdef HALO_64BIT
#ifndef _WIN32
	/* (no swap reserved for these, as for the heap, xbox_heap.c: pages are
	backed when touched, and a small machine refuses the whole window
	otherwise) */
	if (mmap(xbox_pointer(PLATFORM_CONTIGUOUS_BASE), PLATFORM_CONTIGUOUS_SIZE, PROT_READ | PROT_WRITE,
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0) != xbox_pointer(PLATFORM_CONTIGUOUS_BASE))
	{
		platform_log("cannot commit the Xbox contiguous memory window (%s)", strerror(errno));
		abort();
	}
#else
	/* Windows has no MAP_NORESERVE: a read-write mapping is committed whole,
	against memory and the page file. The window stays as the address
	space's reservation left it, and a block's pages are committed as it is
	allocated (clear_block's mapping: win32_posix.c's mmap commits inside a
	reservation), so the commit charge follows the blocks the game has
	taken, not the window's size. Nothing reads or writes the window
	outside a block. */
#endif
	/* Custom Edition maps' tag cache, and the room above it (platform.h) */
	if (mmap(xbox_pointer(PLATFORM_CE_TAG_CACHE_BASE), PLATFORM_CE_TAG_CACHE_SIZE + PLATFORM_CE_CONVERSION_ROOM_SIZE,
		PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0) !=
		xbox_pointer(PLATFORM_CE_TAG_CACHE_BASE))
	{
		platform_log("cannot commit Custom Edition maps' tag cache (%s)", strerror(errno));
	}
	else
	{
		platform_ce_tag_cache_ready = TRUE;
		platform_ce_conversion_room = PLATFORM_CE_CONVERSION_ROOM_SIZE;
	}
	arena_reserved = TRUE;
}

void xbox_address_out_of_range(void const *pointer)
{
	platform_log("pointer %p is outside the Xbox address space and cannot be stored in 32 bits", pointer);
	abort();
#endif
}
#endif /* HALO_WINDOW_TRANSLATED */

BOOL platform_is_contiguous(const void *address)
{
#ifdef HALO_64BIT
	unsigned long long offset = PLATFORM_XBOX_OFFSET(address);
#else
	unsigned long value = (unsigned long)address;
#endif

#ifdef HALO_64BIT
	return offset >= PLATFORM_CONTIGUOUS_BASE && offset - PLATFORM_CONTIGUOUS_BASE < PLATFORM_CONTIGUOUS_SIZE;
#else
	return value >= PLATFORM_CONTIGUOUS_BASE && value - PLATFORM_CONTIGUOUS_BASE < PLATFORM_CONTIGUOUS_SIZE;
#endif
}

#ifdef HALO_64BIT
static unsigned int contiguous_page(const void *address)
#else
static BOOL pages_free(unsigned long first, unsigned long count)
#endif
{
#ifdef HALO_64BIT
	return (xbox_address(address) - PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES;
}

/* Change the host protection of the host pages that [address, address +
size) covers completely; returns FALSE (with errno) on failure. */
static BOOL protect_host_pages(void *address, size_t size, int protection)
{
	uintptr_t mask = platform_host_page_size - 1;
	uintptr_t start = ((uintptr_t)address + mask) & ~mask;
	uintptr_t end = ((uintptr_t)address + size) & ~mask;

	if (end <= start)
		return TRUE;
	return mprotect((void *)start, end - start, protection) == 0;
}

/* The host protection a host page should have: that of its Xbox pages when
they all agree, read-write otherwise (free pages are read-write). */
static int host_page_protection(uintptr_t host_page)
{
	unsigned int first = contiguous_page((void *)host_page);
	unsigned int count = platform_host_page_size / PAGE_SIZE_BYTES;
	DWORD protect = page_protection[first];
	unsigned int page;

	for (page = first + 1; page < first + count && page < CONTIGUOUS_PAGE_COUNT; page++)
	{
		if (page_protection[page] != protect)
			return PROT_READ | PROT_WRITE;
	}
	return protect ? protection_to_host(protect) : PROT_READ | PROT_WRITE;
}

/* Give every host page that [address, address + size) touches the
protection host_page_protection says. A block allocated or freed takes its
host pages back from the memory watch, which leaves them as it last made
them: read-only where the renderer watched a texture there, even a host page
the block only shares with its neighbour. */
static void reprotect_host_pages(void *address, size_t size)
{
	uintptr_t mask = platform_host_page_size - 1;
	uintptr_t start = (uintptr_t)address & ~mask;
	uintptr_t end = ((uintptr_t)address + size + mask) & ~mask;
	uintptr_t host_page;

	for (host_page = start; host_page < end; host_page += platform_host_page_size)
		mprotect((void *)host_page, platform_host_page_size, host_page_protection(host_page));
}

/* Zero a new block. The host pages it covers completely are mapped afresh,
which zeroes them without touching them: the memory is taken only once the
game writes there (a 128 MB texture cache that a map fills a fifth of, or a
dedicated server's, which draws nothing). Those pages are free until the
block takes them, so read-write, as a fresh mapping is. The host pages it
shares with a neighbour are cleared. On Windows the mapping is what commits
the block (the window is only reserved): if Windows refuses, nothing is
touched, it is said, and the block is not made (FALSE). */
static BOOL clear_block(void *address, size_t size)
{
	uintptr_t mask = platform_host_page_size - 1;
	uintptr_t start = ((uintptr_t)address + mask) & ~mask;
	uintptr_t end = ((uintptr_t)address + size) & ~mask;

	if (end <= start || mmap((void *)start, end - start, PROT_READ | PROT_WRITE,
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0) != (void *)start)
	{
#ifdef _WIN32
		/* (Windows' own reason: errno has only a few of them) */
		char reason[160];
		unsigned long error = mmap_last_error(reason, sizeof(reason));

		platform_log("not enough memory: Windows would not commit %lu KB for a block of the Xbox's memory "
			"(error %lu: %s)", (unsigned long)(size >> 10), error, reason[0] ? reason : strerror(errno));
		return FALSE;
#else
		memset(address, 0, size);
		return TRUE;
#endif
	}
	memset(address, 0, start - (uintptr_t)address);
	memset((void *)end, 0, (uintptr_t)address + size - end);
	return TRUE;
}

static BOOL pages_free(unsigned int first, unsigned int count)
{
	unsigned int page;
#else
	unsigned long page;
#endif

	if (first + count > CONTIGUOUS_PAGE_COUNT)
		return FALSE;
	for (page = first; page < first + count; page++)
	{
		if (page_protection[page])
			return FALSE;
	}
	return TRUE;
}

#if defined(HALO_VITA_CONSOLE)
/* ---------- (debug, HALO_HEAP_LEDGER=2 or more) who holds the contiguous
room: each block's asker - the caller of platform_contiguous_alloc, or what
the Direct3D layer says of its resource with platform_contiguous_note (its
kind, and who asked Direct3D for it) -, added up by platform_contiguous_ledger */
static struct contiguous_asker
{
	void *asker;
	int kind;
} *contiguous_askers;

/* (the lock held) */
static int contiguous_ledger_on(void)
{
	static int asked;

	if (!asked)
	{
		const char *setting = getenv("HALO_HEAP_LEDGER");

		asked = 1;
		if (setting && atoi(setting) >= 2)
			contiguous_askers = calloc(CONTIGUOUS_PAGE_COUNT, sizeof(*contiguous_askers));
	}
	return contiguous_askers != NULL;
}

void platform_contiguous_note(void *address, void *asker, int kind)
{
	pthread_mutex_lock(&arena_lock);
	if (contiguous_ledger_on() && platform_is_contiguous(address))
	{
		unsigned long first = contiguous_page(address);

		contiguous_askers[first].asker = asker;
		contiguous_askers[first].kind = kind;
	}
	pthread_mutex_unlock(&arena_lock);
}

void platform_contiguous_ledger(char const *what)
{
	enum { GROUPS = 256, LISTED = 28 };
	static struct
	{
		void *asker;
		int kind;
		unsigned long pages, blocks, largest;
	} groups[GROUPS];
	static const char *const kinds[] = { "a block", "textures", "vertex buffers", "index buffers", "other Direct3D resources" };
	unsigned long page, used = 0, n, listed, free_pages = 0, run = 0, longest = 0;

	pthread_mutex_lock(&arena_lock);
	if (!contiguous_ledger_on())
	{
		pthread_mutex_unlock(&arena_lock);
		return;
	}
	memset(groups, 0, sizeof(groups));
	for (page = 0; page < CONTIGUOUS_PAGE_COUNT; page++)
	{
		unsigned long count = block_page_count[page];

		if (page_protection[page])
			run = 0;
		else if (free_pages++, ++run > longest)
			longest = run;
		if (!count)
			continue;
		for (n = 0; n < used && (groups[n].asker != contiguous_askers[page].asker || groups[n].kind != contiguous_askers[page].kind); n++)
			;
		if (n == GROUPS)
			continue;
		if (n == used)
		{
			groups[n].asker = contiguous_askers[page].asker;
			groups[n].kind = contiguous_askers[page].kind;
			used++;
		}
		groups[n].pages += count;
		groups[n].blocks++;
		if (count > groups[n].largest)
			groups[n].largest = count;
	}
	platform_log("contiguous ledger (%s): %lu KB in use of %lu KB, %lu KB free, the longest free run %lu KB", what,
		contiguous_pages_in_use * (PAGE_SIZE_BYTES / 1024), (unsigned long)CONTIGUOUS_PAGE_COUNT * (PAGE_SIZE_BYTES / 1024),
		free_pages * (PAGE_SIZE_BYTES / 1024), longest * (PAGE_SIZE_BYTES / 1024));
	for (listed = 0; listed < LISTED; listed++)
	{
		unsigned long best = 0;

		for (n = 1; n < used; n++)
			if (groups[n].pages > groups[best].pages)
				best = n;
		if (!used || !groups[best].pages)
			break;
		platform_log("contiguous ledger (%s): %lu KB in %lu blocks (the largest %lu KB): %s for %p", what,
			groups[best].pages * (PAGE_SIZE_BYTES / 1024), groups[best].blocks, groups[best].largest * (PAGE_SIZE_BYTES / 1024),
			kinds[groups[best].kind >= 0 && groups[best].kind < 5 ? groups[best].kind : 0], groups[best].asker);
		groups[best].pages = 0;
	}
	pthread_mutex_unlock(&arena_lock);
}
#endif

void *platform_contiguous_alloc(unsigned long size, unsigned long alignment,
	unsigned long physical_address, DWORD protect)
{
	unsigned long count = (size + PAGE_SIZE_BYTES - 1) / PAGE_SIZE_BYTES;
	unsigned long alignment_pages = alignment > PAGE_SIZE_BYTES ? alignment / PAGE_SIZE_BYTES : 1;
	unsigned long first = CONTIGUOUS_PAGE_COUNT;
	unsigned long page;
	void *address;

	if (!count)
		count = 1;
	protect &= ~(PAGE_WRITECOMBINE | PAGE_NOCACHE);
	if (!protect)
		protect = PAGE_READWRITE;

	pthread_mutex_lock(&arena_lock);
	if (!arena_reserved)
	{
		pthread_mutex_unlock(&arena_lock);
		return NULL;
	}
	if (physical_address != PLATFORM_ANY_PHYSICAL_ADDRESS)
	{
		unsigned long wanted = (physical_address & ~PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES;

		if (pages_free(wanted, count))
			first = wanted;
	}
	else if (count <= CONTIGUOUS_PAGE_COUNT)
	{
		/* top-down first fit, like the Xbox contiguous allocator */
		unsigned long candidate = CONTIGUOUS_PAGE_COUNT - count;

		for (;;)
		{
			candidate -= candidate % alignment_pages;
			if (pages_free(candidate, count))
			{
				first = candidate;
				break;
			}
			if (candidate == 0)
				break;
			candidate--;
		}
	}
	if (first == CONTIGUOUS_PAGE_COUNT)
	{
#ifdef HALO_CONSOLE_WINDOW_HIGH
		/* (a console's smaller window: what was free when a block found no
		room - the pages free in all, their longest run, the blocks held) */
		static int told;

		if (physical_address == PLATFORM_ANY_PHYSICAL_ADDRESS && told++ < 12)
		{
			unsigned long free_pages = 0, run = 0, longest = 0, blocks = 0;

			for (page = 0; page < CONTIGUOUS_PAGE_COUNT; page++)
			{
				if (page_protection[page])
					run = 0;
				else if (free_pages++, ++run > longest)
					longest = run;
				if (block_page_count[page])
					blocks++;
			}
			platform_log("contiguous memory: no room for %lu KB: %lu KB free of %lu KB, the longest free run %lu KB, %lu blocks",
				(unsigned long)(count * PAGE_SIZE_BYTES >> 10), (unsigned long)(free_pages * PAGE_SIZE_BYTES >> 10),
				(unsigned long)((unsigned long)CONTIGUOUS_PAGE_COUNT * PAGE_SIZE_BYTES >> 10),
				(unsigned long)(longest * PAGE_SIZE_BYTES >> 10), blocks);
			/* (the first times: each block of 1 MB or more, from the top) */
			if (told <= 3)
			{
				for (page = CONTIGUOUS_PAGE_COUNT; page-- > 0;)
				{
					if ((unsigned long)block_page_count[page] * PAGE_SIZE_BYTES >= 1024UL * 1024UL)
						platform_log("contiguous memory: %lu KB at 0x%08lx", (unsigned long)block_page_count[page] * PAGE_SIZE_BYTES >> 10,
							(unsigned long)(PLATFORM_CONTIGUOUS_BASE + page * PAGE_SIZE_BYTES));
				}
			}
		}
#endif
		pthread_mutex_unlock(&arena_lock);
		return NULL;
	}

#ifdef HALO_64BIT
	address = xbox_pointer(PLATFORM_CONTIGUOUS_BASE + first * PAGE_SIZE_BYTES);
	/* (a host page it shares with a texture the renderer watches is
	read-only: made writable, as a write would make it, before the watch
	forgets it; else zeroing the block faults where no watch is left to
	take the fault) */
	memory_watch_prepare_write(address, count * PAGE_SIZE_BYTES);
#else
	address = (void *)(PLATFORM_CONTIGUOUS_BASE + first * PAGE_SIZE_BYTES);
#endif
	memory_watch_forget(address, count * PAGE_SIZE_BYTES);
#ifdef HALO_64BIT
	/* a block starts out zeroed (its pages still free, so read-write), then
	takes its protection */
	reprotect_host_pages(address, count * PAGE_SIZE_BYTES);
	if (!clear_block(address, count * PAGE_SIZE_BYTES))
	{
		/* (its pages still free: none was marked) */
		pthread_mutex_unlock(&arena_lock);
		return NULL;
	}
#else
	/* map fresh zeroed pages over the reservation */
	if (mmap(address, count * PAGE_SIZE_BYTES, protection_to_host(protect),
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) != address)
	{
		pthread_mutex_unlock(&arena_lock);
		return NULL;
	}
#endif
	for (page = first; page < first + count; page++)
		page_protection[page] = protect;
	block_page_count[first] = count;
#if defined(HALO_VITA_CONSOLE)
	{
		/* (HALO_CONTIGUOUS_LOG=1: each block of 256 KB or more) */
		static int log_on = -1;

		if (log_on < 0)
			log_on = getenv("HALO_CONTIGUOUS_LOG") && atoi(getenv("HALO_CONTIGUOUS_LOG"));
		if (log_on && count * PAGE_SIZE_BYTES >= 0x40000)
			platform_log("contiguous: %lu KB at 0x%08lx (%s)", count * (PAGE_SIZE_BYTES / 1024),
				(unsigned long)PLATFORM_CONTIGUOUS_BASE + first * PAGE_SIZE_BYTES,
				physical_address == PLATFORM_ANY_PHYSICAL_ADDRESS ? "top-down" : "placed");
	}
	if (physical_address == PLATFORM_ANY_PHYSICAL_ADDRESS && first < contiguous_lowest_any)
		contiguous_lowest_any = first;
	if (contiguous_ledger_on())
	{
		contiguous_askers[first].asker = __builtin_return_address(0);
		contiguous_askers[first].kind = 0;
	}
	contiguous_pages_in_use += count;
	if (contiguous_pages_in_use > contiguous_pages_most)
		contiguous_pages_most = contiguous_pages_in_use;
#endif
#ifdef HALO_64BIT
	if (protection_to_host(protect) != (PROT_READ | PROT_WRITE))
		reprotect_host_pages(address, count * PAGE_SIZE_BYTES);
#endif
	pthread_mutex_unlock(&arena_lock);
	return address;
}

#if defined(HALO_CONSOLE_GPU_RESOURCE_HOOKS) || defined(HALO_CONSOLE_NO_WRITE_WATCH)
/* the length of the block address is the start of, or 0 */
unsigned long platform_contiguous_block_size(const void *address)
{
	unsigned long first, count = 0;

	if (!platform_is_contiguous(address))
		return 0;
#ifdef HALO_64BIT
	first = contiguous_page(address);
#else
	first = ((unsigned long)address - PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES;
#endif
	pthread_mutex_lock(&arena_lock);
	count = block_page_count[first];
	pthread_mutex_unlock(&arena_lock);
	return count * PAGE_SIZE_BYTES;
}
#endif

#if defined(HALO_VITA_CONSOLE)
/* the contiguous room's figures in KB: in use, the most in use, and the
Xbox address of the lowest block placed top-down (the window's top if none) */
void platform_contiguous_report(unsigned long *in_use_kb, unsigned long *most_kb, unsigned long *lowest_any)
{
	pthread_mutex_lock(&arena_lock);
	*in_use_kb = contiguous_pages_in_use * (PAGE_SIZE_BYTES / 1024);
	*most_kb = contiguous_pages_most * (PAGE_SIZE_BYTES / 1024);
	*lowest_any = (unsigned long)PLATFORM_CONTIGUOUS_BASE + (contiguous_lowest_any == (unsigned long)-1 ?
		CONTIGUOUS_PAGE_COUNT : contiguous_lowest_any) * PAGE_SIZE_BYTES;
	pthread_mutex_unlock(&arena_lock);
}
#endif

void platform_contiguous_free(void *address)
{
	unsigned long first, count, page;

	if (!platform_is_contiguous(address))
		return;
#ifdef HALO_64BIT
	first = contiguous_page(address);
#else
	first = ((unsigned long)address - PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES;
#endif
	pthread_mutex_lock(&arena_lock);
	count = block_page_count[first];
	if (count)
	{
		memory_watch_forget(address, count * PAGE_SIZE_BYTES);
#ifndef HALO_64BIT
		mmap(address, count * PAGE_SIZE_BYTES, PROT_NONE,
			MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0);
#endif
		for (page = first; page < first + count; page++)
			page_protection[page] = 0;
		block_page_count[first] = 0;
#if defined(HALO_VITA_CONSOLE)
		contiguous_pages_in_use -= count;
#endif
#ifdef HALO_64BIT
		reprotect_host_pages(address, count * PAGE_SIZE_BYTES);
	}
	pthread_mutex_unlock(&arena_lock);
}

#if defined(HALO_64BIT) && !defined(_WIN32)
/* (the C library may declare madvise only for _GNU_SOURCE or _BSD_SOURCE;
MADV_DONTNEED is 4 on Linux, the BSDs and macOS) */
int madvise(void *address, size_t length, int advice);
#ifndef MADV_DONTNEED
#define MADV_DONTNEED 4
#endif

/* (a dedicated server, after a level loads: h2_map_source_headless) the free
pages' memory given back to the system. A freed block's pages stay resident
on the 64-bit builds until a block takes them again - which zeroes them
(clear_block) -, so what a level's make freed, 100-200 MB of a Halo 3
level's, stayed the server's for as long as it ran. Their contents are
nobody's: given back, a page reads as zeros, as a new block's would. The KB
given back */
unsigned long platform_contiguous_trim(void)
{
	uintptr_t mask = platform_host_page_size - 1;
	unsigned long page = 0, run, given = 0;

	pthread_mutex_lock(&arena_lock);
	if (!arena_reserved)
	{
		pthread_mutex_unlock(&arena_lock);
		return 0;
	}
	while (page < CONTIGUOUS_PAGE_COUNT)
	{
		if (page_protection[page])
		{
			page++;
			continue;
		}
		for (run = page; run < CONTIGUOUS_PAGE_COUNT && !page_protection[run]; run++)
			;
		{
			uintptr_t from = (uintptr_t)xbox_pointer(PLATFORM_CONTIGUOUS_BASE + page * PAGE_SIZE_BYTES);
			uintptr_t to = (uintptr_t)xbox_pointer(PLATFORM_CONTIGUOUS_BASE + run * PAGE_SIZE_BYTES);
			uintptr_t start = (from + mask) & ~mask, end = to & ~mask;

			if (end > start && madvise((void *)start, end - start, MADV_DONTNEED) == 0)
				given += (unsigned long)((end - start) >> 10);
		}
		page = run;
	}
	pthread_mutex_unlock(&arena_lock);
	return given;
}
#else
unsigned long platform_contiguous_trim(void)
{
	return 0;
}
#endif

/* Write into contiguous memory the way the Xbox's DVD and hard disk do:
by DMA, regardless of the CPU's page protection (the game guards its read
buffers PAGE_READONLY while the drive fills them). */
void platform_contiguous_write(void *destination, const void *source, size_t size)
{
	uintptr_t mask = platform_host_page_size - 1;
	uintptr_t start = (uintptr_t)destination & ~mask;
	uintptr_t end = ((uintptr_t)destination + size + mask) & ~mask;
	uintptr_t page;

	if (!size)
		return;
	memory_watch_prepare_write(destination, (unsigned int)size);
	pthread_mutex_lock(&arena_lock);
	mprotect((void *)start, end - start, PROT_READ | PROT_WRITE);
	memcpy(destination, source, size);
	for (page = start; page < end; page += platform_host_page_size)
	{
		int protection = host_page_protection(page);

		if (protection != (PROT_READ | PROT_WRITE))
			mprotect((void *)page, platform_host_page_size, protection);
#endif
	}
	pthread_mutex_unlock(&arena_lock);
}

/* ---------- XAPI */

LPVOID WINAPI XPhysicalAlloc(SIZE_T size, ULONG_PTR physical_address, ULONG_PTR alignment, DWORD protect)
{
	/* A highest-acceptable address inside the window places the block
	there, which is how the game gets its fixed game state and tag cache
	addresses; anything else may go anywhere. */
	void *result = platform_contiguous_alloc(size, alignment,
		physical_address < PLATFORM_CONTIGUOUS_SIZE ? physical_address : PLATFORM_ANY_PHYSICAL_ADDRESS,
		protect);

	if (!result)
	{
#ifdef HALO_64BIT
		platform_log("XPhysicalAlloc: cannot allocate %u bytes (physical address 0x%08x)",
			(unsigned int)size, (unsigned int)physical_address);
#else
		platform_log("XPhysicalAlloc: cannot allocate %lu bytes (physical address 0x%08lx)",
			(unsigned long)size, (unsigned long)physical_address);
#endif
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
	}
	return result;
}

VOID WINAPI XPhysicalFree(LPVOID address)
{
	platform_contiguous_free(address);
}

#ifdef HALO_64BIT
/* Protection is per host page, which holds several Xbox pages on Apple
silicon (16 KB): every host page the range touches takes the protection its
Xbox pages share, or read-write where they differ. So a few bytes made
writable in a read-only block (bink_alloc_permanent) are writable. */
BOOL WINAPI VirtualProtect(LPVOID address, SIZE_T size, DWORD new_protect, PDWORD old_protect)
{
	uintptr_t mask = platform_host_page_size - 1;
	uintptr_t first = (uintptr_t)address & ~mask;
	uintptr_t end = ((uintptr_t)address + size + mask) & ~mask;
	uintptr_t host_page;
	unsigned int page, last;

	if (!platform_is_contiguous(address))
	{
		/* outside the Xbox's pages: the host's own pages */
		if (old_protect)
			*old_protect = PAGE_READWRITE;
		memory_watch_forget(address, size);
		if (!protect_host_pages(address, size, protection_to_host(new_protect)))
		{
			platform_set_last_error_from_errno(errno);
			return FALSE;
		}
		return TRUE;
	}
	pthread_mutex_lock(&arena_lock);
	if (old_protect)
		*old_protect = page_protection[contiguous_page(address)];
	last = contiguous_page((char *)address + (size ? size - 1 : 0));
	for (page = contiguous_page(address); page <= last && page < CONTIGUOUS_PAGE_COUNT; page++)
	{
		if (page_protection[page])
			page_protection[page] = new_protect & ~(PAGE_WRITECOMBINE | PAGE_NOCACHE);
	}
	/* (the whole host pages: their protection changes, and with it what the
	memory watch sees) */
	memory_watch_forget((void *)first, (unsigned int)(end - first));
	for (host_page = first; host_page < end; host_page += platform_host_page_size)
	{
		if (mprotect((void *)host_page, platform_host_page_size, host_page_protection(host_page)) != 0)
		{
			pthread_mutex_unlock(&arena_lock);
			platform_set_last_error_from_errno(errno);
			return FALSE;
		}
	}
	pthread_mutex_unlock(&arena_lock);
	return TRUE;
}
#else
BOOL WINAPI VirtualProtect(LPVOID address, SIZE_T size, DWORD new_protect, PDWORD old_protect)
{
	unsigned long start = (unsigned long)address & ~(PAGE_SIZE_BYTES - 1);
	unsigned long end = ((unsigned long)address + size + PAGE_SIZE_BYTES - 1) & ~(PAGE_SIZE_BYTES - 1);

	if (old_protect)
		*old_protect = platform_is_contiguous(address) ?
			page_protection[(start - PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES] : PAGE_READWRITE;
	memory_watch_forget((void *)start, end - start);
	if (mprotect((void *)start, end - start, protection_to_host(new_protect)) != 0)
	{
		platform_set_last_error_from_errno(errno);
		return FALSE;
	}
	if (platform_is_contiguous((void *)start))
	{
		unsigned long page;

		pthread_mutex_lock(&arena_lock);
		for (page = (start - PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES;
			page < (end - PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES && page < CONTIGUOUS_PAGE_COUNT;
			page++)
		{
			if (page_protection[page])
				page_protection[page] = new_protect & ~(PAGE_WRITECOMBINE | PAGE_NOCACHE);
		}
		pthread_mutex_unlock(&arena_lock);
	}
	return TRUE;
}
#endif

VOID WINAPI XPhysicalProtect(LPVOID address, SIZE_T size, DWORD new_protect)
{
	VirtualProtect(address, size, new_protect, NULL);
}

DWORD WINAPI XQueryMemoryProtect(LPVOID address)
{
	DWORD protect = PAGE_READWRITE;

	if (platform_is_contiguous(address))
	{
		pthread_mutex_lock(&arena_lock);
#ifdef HALO_64BIT
		protect = page_protection[contiguous_page(address)];
#else
		protect = page_protection[((unsigned long)address - PLATFORM_CONTIGUOUS_BASE) / PAGE_SIZE_BYTES];
#endif
		pthread_mutex_unlock(&arena_lock);
		if (!protect)
			protect = PAGE_NOACCESS;
	}
	return protect;
}
