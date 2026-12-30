/*
H3_MEMORY.C

Halo 3 mode (32-bit Linux build): where the process's address space goes,
logged at the points a mission's memory changes - a level's make, a part's,
a mission won and the next one asked for. A 32-bit process has 4 GB of
address space: the Xbox window (512 MB at 0x80000000: the tag cache, the
game state, the texture and sound caches), the libraries and the graphics
driver's mappings, and the C heap (glibc's arena and its own mappings of
large blocks). A make that cannot get a block of tens of MB fails "out of
memory" while the process may still have hundreds of MB free in pieces:
the log names the largest free range as well as the totals.

h3_memory_report(when): one line, "h3 memory: <when>: ...";
HALO_H3_MEMORY_LOG=0 turns it off, =2 also lists the ten largest mappings.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

/* (glibc 2.18: declared under _GNU_SOURCE only) */
extern int pthread_setattr_default_np(pthread_attr_t const *attributes);

void platform_log(char const *format, ...);
void h3_level_spill_figures(unsigned long *held_kb, unsigned long *peak_kb);

/* (the system's own open and read: this mode's fopen is the game's, which
maps paths to its data folder - h2_port.h) */
#include <unistd.h>
extern int open(char const *path, int flags, ...);

/* a /proc file read whole (NUL-ended) into buffer; FALSE if not */
static int h3m_read(char const *path, char *buffer, unsigned long size)
{
	int fd = open(path, 0);
	unsigned long got = 0;

	if (fd < 0)
		return 0;
	while (got + 1 < size)
	{
		int n = read(fd, buffer + got, (unsigned int)(size - 1 - got));

		if (n <= 0)
			break;
		got += (unsigned long)n;
	}
	close(fd);
	buffer[got] = 0;
	return 1;
}

/* (halo2_mode.c, as Halo 3 mode is picked - before the renderer and the
game's workers start) the default stack of the threads made after: the
process's stack limit otherwise (16 MB under some shells, 8 MB by default),
which every thread takes of the 32-bit address space whether it uses it or
not: 74 threads at start (the game's 40, a software renderer's 32) held 1.2
GB of it at 16 MB. Threads that need more ask for it (the level's make 8 MB,
the parts' worker 16 MB). HALO_H3_THREAD_STACK_KB: the size (4096; 0: the
limit's, as before) */
static long h3m_stack_kb;          /* (the stack set, 0 none yet) */
static long h3m_arenas;            /* (the C heap's arenas, 0 not set) */

/* (glibc's malloc.h) */
extern int mallopt(int parameter, int value);
#define H3M_M_ARENA_MAX (-8)

/* the C heap's arenas held to a few: glibc gives each thread that allocates
an arena of its own (up to twice the cores on a 32-bit process: 64 here),
and each part made on a new worker thread, each level made on its own
thread, and the bitmaps' workers left free space in arenas no other thread
used: the arenas came to 1.1 GB of the address space, 950 MB of it free,
by 020's middle on 010's tour (HALO_H3_TEST_TOUR); at 010's 15th stop 379
MB of arenas with glibc's count, 279 MB with two. HALO_H3_MALLOC_ARENAS: how
many (2; 0: glibc's own) */
static void h3m_arenas_set(void)
{
	char const *setting = getenv("HALO_H3_MALLOC_ARENAS");
	long arenas = setting ? atol(setting) : 2;

	if (arenas <= 0 || h3m_arenas)
		return;
	if (mallopt(H3M_M_ARENA_MAX, (int)arenas))
		h3m_arenas = arenas;
}

static long h3m_stack_set(void)
{
	char const *setting = getenv("HALO_H3_THREAD_STACK_KB");
	long kb = setting ? atol(setting) : 4096;
	pthread_attr_t attributes;

	if (kb <= 0 || h3m_stack_kb)
		return 0;
	if (kb < 256)
		kb = 256;
	if (pthread_attr_init(&attributes) != 0)
		return 0;
	if (pthread_attr_setstacksize(&attributes, (size_t)kb * 1024) == 0 && pthread_setattr_default_np(&attributes) == 0)
		h3m_stack_kb = kb;
	pthread_attr_destroy(&attributes);
	return h3m_stack_kb;
}

void h3_memory_mode_started(void)
{
	h3m_arenas_set();
	if (h3m_arenas)
		platform_log("h3 memory: the C heap in %ld arenas (HALO_H3_MALLOC_ARENAS)", h3m_arenas);
	if (h3m_stack_set())
		platform_log("h3 memory: threads made from now on have %ld KB stacks (HALO_H3_THREAD_STACK_KB)", h3m_stack_kb);
	else if (h3m_stack_kb)
		platform_log("h3 memory: threads have %ld KB stacks from the start (--mode halo3; HALO_H3_THREAD_STACK_KB)", h3m_stack_kb);
}

/* (at start-up, before the renderer's and the game's threads: the mode is
read later, after the window - and a software renderer's 32 threads - are
made) a command line that asks for Halo 3 mode (--mode halo3) has the
stacks set at once */
__attribute__((constructor)) static void h3m_start(void)
{
	static char line[4096];
	unsigned long length, i;
	int mode_next = 0;

	/* (its arguments NUL-separated) */
	{
		int fd = open("/proc/self/cmdline", 0);
		int n;

		if (fd < 0)
			return;
		n = read(fd, line, sizeof(line) - 1);
		close(fd);
		if (n <= 0)
			return;
		length = (unsigned long)n;
		line[length] = 0;
	}
	for (i = 0; i < length; i += strlen(line + i) + 1)
	{
		/* (ODST's id too: Halo 3 mode on its maps) */
		/* (and Halo 3's picks by their set: halo3_mcc, halo3_xbox360) */
		if ((mode_next && (!strcmp(line + i, "halo3") || !strcmp(line + i, "halo3odst") ||
			!strncmp(line + i, "halo3_", 6))) ||
			!strcmp(line + i, "--mode=halo3") || !strcmp(line + i, "--mode=halo3odst") ||
			!strncmp(line + i, "--mode=halo3_", 13))
		{
			h3m_arenas_set();
			h3m_stack_set();
			return;
		}
		mode_next = !strcmp(line + i, "--mode");
	}
}

#if defined(__linux__) && !defined(HALO_MUSL) && !defined(HALO_ANDROID)
/* (glibc's malloc.h) */
extern int malloc_trim(size_t pad);

/* the process's resident memory, KB (0: not known) */
static unsigned long h3m_resident_kb(void)
{
	char text[128];
	unsigned long pages = 0, resident = 0;

	if (!h3m_read("/proc/self/statm", text, sizeof(text)) || sscanf(text, "%lu %lu", &pages, &resident) != 2)
		return 0;
	return resident * ((unsigned long)sysconf(_SC_PAGESIZE) / 1024);
}
#endif

/* (halo2_mode.c, as Halo 2 mode is picked) the C heap gives large blocks
back to the system as they are freed. Each map's HUD pictures (some 24 MB) are
decoded on a new thread; glibc raises its own thresholds to such blocks'
sizes, so they come from the thread's arena and stay there once freed, in one
arena after another: over 50 minutes of quick map changes a client came to
hold 700 MB of free heap, with 110 MB in use from the first level on. Set by
hand the thresholds stay put, for the arenas made already too (Halo 3 mode's
limit on the arenas comes too late here: the window's and the renderer's
threads have theirs before the mode is known). HALO_H2_HEAP_KEEP_KB: the size
(1024; 0: glibc's own) */
void h2_memory_mode_started(void)
{
#if defined(__linux__) && !defined(HALO_MUSL) && !defined(HALO_ANDROID)
	/* (glibc's malloc.h) */
	enum { TRIM_THRESHOLD = -1, MMAP_THRESHOLD = -3 };
	char const *setting = getenv("HALO_H2_HEAP_KEEP_KB");
	long kb = setting ? atol(setting) : 1024;

	if (kb > 0 && kb <= 16384 && mallopt(MMAP_THRESHOLD, (int)(kb * 1024)) && mallopt(TRIM_THRESHOLD, (int)(kb * 1024)))
		platform_log("h2 memory: freed heap blocks of %ld KB and up go back to the system (HALO_H2_HEAP_KEEP_KB)", kb);
#endif
}

/* (halo2_mode.c, a Halo 2 level loaded) and the free pages between the blocks
still in use, which the thresholds leave: what a level's make freed in small
pieces, some 50 MB. About a millisecond of the load. HALO_H2_HEAP_TRIM=0: kept */
void h2_memory_level_loaded(void)
{
#if defined(__linux__) && !defined(HALO_MUSL) && !defined(HALO_ANDROID)
	unsigned long long vita_host_time_us(void);
	char const *setting = getenv("HALO_H2_HEAP_TRIM");
	unsigned long long started;
	unsigned long before, after;

	if (setting && !atol(setting))
		return;
	before = h3m_resident_kb();
	started = vita_host_time_us();
	malloc_trim(0);
	started = vita_host_time_us() - started;
	after = h3m_resident_kb();
	platform_log("h2 memory: the C heap's free pages given back in %.1f ms: %lu KB resident, %lu KB before",
		(double)started / 1000.0, after, before);
#endif
}

/* the next line of text at *at (NULL at its end) */
static char *h3m_line(char **at)
{
	char *line = *at, *end;

	if (!line || !*line)
		return NULL;
	end = strchr(line, '\n');
	if (end)
		*end = 0, *at = end + 1;
	else
		*at = line + strlen(line);
	return line;
}

static char h3m_buffer[512 * 1024];
/* (the buffer's: the game thread and the parts' worker both report) */
static pthread_mutex_t h3m_lock = PTHREAD_MUTEX_INITIALIZER;

#if defined(__GLIBC__) && !defined(HALO_VITA)
struct h3m_mallinfo2 { size_t arena, ordblks, smblks, hblks, hblkhd, usmblks, fsmblks, uordblks, fordblks, keepcost; };
extern struct h3m_mallinfo2 h3m_mallinfo2(void) __asm__("mallinfo2");
#endif

struct h3m_mapping
{
	unsigned long long start, end;
	char name[64];
};

static int h3m_off(void)
{
	char const *setting = getenv("HALO_H3_MEMORY_LOG");

	return setting && !strcmp(setting, "0");
}

/* the process's figures (KB): its mapped total, the Xbox window's part,
the anonymous mappings outside it (the C heap's large blocks, the driver's),
the files', and the largest free range below 4 GB */
static void h3m_figures(unsigned long *mapped_kb, unsigned long *largest_free_kb, unsigned long *heap_in_use_kb)
{
	char *at = h3m_buffer, *line;
	unsigned long long previous_end = 0x10000ULL, largest = 0, mapped = 0;

	if (h3m_read("/proc/self/maps", h3m_buffer, sizeof(h3m_buffer)))
	{
		while ((line = h3m_line(&at)) != NULL)
		{
			unsigned long long start, end;

			if (sscanf(line, "%llx-%llx", &start, &end) != 2)
				continue;
			if (start > previous_end && start - previous_end > largest)
				largest = start - previous_end;
			if (end > previous_end)
				previous_end = end;
			mapped += end - start;
		}
		if (previous_end < 0xFFFF0000ULL && 0xFFFF0000ULL - previous_end > largest)
			largest = 0xFFFF0000ULL - previous_end;
	}
	if (mapped_kb)
		*mapped_kb = (unsigned long)(mapped / 1024);
	if (largest_free_kb)
		*largest_free_kb = (unsigned long)(largest / 1024);
	if (heap_in_use_kb)
	{
#if defined(__GLIBC__) && !defined(HALO_VITA)
		struct h3m_mallinfo2 info = h3m_mallinfo2();

		*heap_in_use_kb = (unsigned long)((info.uordblks + info.hblkhd) / 1024);
#else
		*heap_in_use_kb = 0;
#endif
	}
}

static void h3m_report(char const *when)
{
	char *at = h3m_buffer, *line;
	unsigned long long previous_end = 0x10000ULL, largest = 0, second = 0;
	unsigned long long mapped = 0, window = 0, window_free = 0, anonymous = 0, files = 0, gpu = 0, free_total = 0;
	unsigned long rss_kb = 0, peak_kb = 0;
	struct h3m_mapping top[10];
	int verbose, i;

	if (h3m_off())
		return;
	verbose = getenv("HALO_H3_MEMORY_LOG") && atoi(getenv("HALO_H3_MEMORY_LOG")) >= 2;
	memset(top, 0, sizeof(top));
	if (!h3m_read("/proc/self/maps", h3m_buffer, sizeof(h3m_buffer)))
		return;
	while ((line = h3m_line(&at)) != NULL)
	{
		unsigned long long start, end, size;
		char name[256] = "", permissions[8] = "";

		if (sscanf(line, "%llx-%llx %7s %*s %*s %*s %255s", &start, &end, permissions, name) < 2)
			continue;
		if (start > previous_end)
		{
			unsigned long long gap = start - previous_end;

			free_total += gap;
			if (gap > largest)
				second = largest, largest = gap;
			else if (gap > second)
				second = gap;
		}
		if (end > previous_end)
			previous_end = end;
		size = end - start;
		mapped += size;
		if (start < 0xA0000000ULL && end > 0x80000000ULL)
		{
			/* (the window's part of it: a block of the heap's may lie against its end) */
			unsigned long long lo = start > 0x80000000ULL ? start : 0x80000000ULL, hi = end < 0xA0000000ULL ? end : 0xA0000000ULL;

			window += hi - lo;
			anonymous += size - (hi - lo);
			/* (the window's room not handed out yet: reserved, no access) */
			if (permissions[0] == '-' && permissions[1] == '-')
				window_free += hi - lo;
		}
		else if (strstr(name, "/dev/dri") || strstr(name, "drm") || strstr(name, "nvidia"))
			gpu += size;
		else if (name[0] == '/' )
			files += size;
		else
			anonymous += size;
		if (verbose)
		{
			for (i = 0; i < 10; i++)
			{
				if (size > top[i].end - top[i].start)
				{
					memmove(&top[i + 1], &top[i], sizeof(top[0]) * (size_t)(9 - i));
					top[i].start = start;
					top[i].end = end;
					snprintf(top[i].name, sizeof(top[i].name), "%s", name);
					break;
				}
			}
		}
	}
	if (previous_end < 0xFFFF0000ULL)
	{
		unsigned long long gap = 0xFFFF0000ULL - previous_end;

		free_total += gap;
		if (gap > largest)
			second = largest, largest = gap;
		else if (gap > second)
			second = gap;
	}
	at = h3m_buffer;
	if (h3m_read("/proc/self/status", h3m_buffer, sizeof(h3m_buffer)))
	{
		while ((line = h3m_line(&at)) != NULL)
		{
			sscanf(line, "VmRSS: %lu", &rss_kb);
			sscanf(line, "VmPeak: %lu", &peak_kb);
		}
	}
	{
		unsigned long heap_kb = 0, arena_kb = 0, arena_free_kb = 0;
#if defined(__GLIBC__) && !defined(HALO_VITA)
		struct h3m_mallinfo2 info = h3m_mallinfo2();

		heap_kb = (unsigned long)((info.uordblks + info.hblkhd) / 1024);
		arena_kb = (unsigned long)(info.arena / 1024);
		arena_free_kb = (unsigned long)(info.fordblks / 1024);
#endif
		unsigned long spill_kb = 0, spill_peak_kb = 0;

		h3_level_spill_figures(&spill_kb, &spill_peak_kb);
		platform_log("h3 memory: %s: mapped %llu MB (window %llu - %llu of it free -, anonymous %llu, files %llu, driver %llu), free %llu MB, "
			"the largest free range %llu MB (next %llu MB); the C heap %lu MB in use (arena %lu MB, %lu MB of it free); "
			"resident %lu MB, peak mapped %lu MB; the spill %lu MB (%lu MB at most, outside the address space)",
			when, mapped >> 20, window >> 20, window_free >> 20, anonymous >> 20, files >> 20, gpu >> 20, free_total >> 20, largest >> 20, second >> 20,
			heap_kb / 1024, arena_kb / 1024, arena_free_kb / 1024, rss_kb / 1024, peak_kb / 1024, spill_kb / 1024, spill_peak_kb / 1024);
	}
	if (verbose)
	{
		for (i = 0; i < 10 && top[i].end; i++)
			platform_log("h3 memory:   %08llx-%08llx %6llu MB %s", top[i].start, top[i].end, (top[i].end - top[i].start) >> 20,
				top[i].name);
	}
}

void h3_memory_figures(unsigned long *mapped_kb, unsigned long *largest_free_kb, unsigned long *heap_in_use_kb)
{
	pthread_mutex_lock(&h3m_lock);
	h3m_figures(mapped_kb, largest_free_kb, heap_in_use_kb);
	pthread_mutex_unlock(&h3m_lock);
}

void h3_memory_report(char const *when)
{
	if (h3m_off())
		return;
	pthread_mutex_lock(&h3m_lock);
	h3m_report(when);
	pthread_mutex_unlock(&h3m_lock);
}
