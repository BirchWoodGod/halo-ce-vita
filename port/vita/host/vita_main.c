/*
VITA_MAIN.C

The process: the data folder, the log, the settings passed as environment
variables, the clocks, and the game's main (the game's
source/shell/shell_xbox.c, renamed halo_main for the Vita build), which
runs on a thread of its own with a large stack.

Everything is kept in VITA_DATA_DIRECTORY (ux0:data/warthog-vita for a release,
ux0:data/warthog-vita-dev for a dev build;
port/vita/build.py), never the released Halo CE Vita's folder:

    maps/          the Xbox disc's maps (ui.map, bloodgulch.map, ...)
    config.toml    the settings (the game's port_config.c)
    saves/         profiles and saved games
    logs/          the game's log (debug.txt)
    halo.log       this side's log; halo-prev.log the run before's
    env.txt        optional NAME=value lines set in the environment first

The game files - maps/, the Halo 2 and Halo 3 map files, the levels compiled
from them on a PC (vitamaps/), the Xbox's cache drives, the shader cache -
are in the game folder, which is that folder unless the player chose, or the
start found, its like on uma0: or imc0: (include/vita_folder.h). config.toml,
saves/, logs/, the logs and env.txt are in the data folder on ux0: always.
*/

#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/error.h>
#include <psp2/io/stat.h>
#include <psp2/io/fcntl.h>
#include <psp2/apputil.h>
#include <psp2/appmgr.h>
#include <psp2/power.h>

#include <malloc.h>
#include <pthread.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "vita_folder.h"
#include "vita_host.h"
#include "vita_update.h"
#include "vita_version.h"

#ifndef VITA_DATA_DIRECTORY
#define VITA_DATA_DIRECTORY "ux0:data/warthog-vita"
#endif
#ifndef HALO_VERSION
#define HALO_VERSION "unknown"
#endif

/* newlib's heap (malloc): the platform layer's and the libraries'. The game's
own allocations are in the Xbox window's heap (the translated layout's
xbox_heap.c), so this is smaller than Halo CE Vita's 48 MB, which held both */
#if defined(HALO_HALO2) && defined(HALO_VITA_SMALL_BUFFERS)
/* (a device build of the modes, build.py: 28 MB, the network's pool being
4 MB of it where it was 8 - vita_net.c) */
unsigned int _newlib_heap_size_user = 28 * 1024 * 1024;
#elif defined(HALO_HALO2)
/* (the Halo 2 and Halo 3 modes' units allocate in the window, which is 80 MB
larger for them: build.py; 24 MB left the texture decoder 1.4 MB on Lockout) */
unsigned int _newlib_heap_size_user = 32 * 1024 * 1024;
#else
/* (34 MB, 40 until 0.9.3: the game's own static data grew by 6.7 MB with
0.9.3 - the map checks' claims, the node matrix memos - and the Vita had no
user RAM left at the main menu; the C heap's most on the device is 27.5 MB,
on b30) */
unsigned int _newlib_heap_size_user = 34 * 1024 * 1024;
#endif

/* the game's frames are large (the AI's firing position search overflowed
the main thread's default stack on hardware; Linux gives 8 MB) */
#ifdef HALO_VITA_SMALL_BUFFERS
/* (a device build of the modes: 2 MB; the game's update, whose frames are
the large ones, runs on the tick's thread. On Guardian the game thread went
101 KB deep - HALO_STACK_LOG=1 says how deep each thread has been. The
watchdog's and the heartbeat's threads: 128 KB each, 1 MB elsewhere) */
#define GAME_THREAD_STACK_SIZE (2 * 1024 * 1024)
#define SMALL_THREAD_STACK_SIZE (128 * 1024)
#else
#define GAME_THREAD_STACK_SIZE (16 * 1024 * 1024)
#define SMALL_THREAD_STACK_SIZE (1024 * 1024)
#endif

int halo_main(int argc, char **argv);
void vita_host_memory_low_sample(void);

const char *vita_host_data_directory(void)
{
	return VITA_DATA_DIRECTORY;
}

/* ---------- threads */

struct thread_start
{
	void (*function)(void *);
	void *argument;
};

static int thread_trampoline(SceSize size, void *argument)
{
	struct thread_start start = *(struct thread_start *)argument;

	(void)size;
	start.function(start.argument);
	return 0;
}

int vita_host_thread_start_stack(const char *name, void (*function)(void *), void *argument, int core, int priority,
	int stack_size)
{
	static const int masks[3] = { 0x10000, 0x20000, 0x40000 }; /* SCE_KERNEL_CPU_MASK_USER_0..2 */
	struct thread_start start;
	SceUID thread;

	start.function = function;
	start.argument = argument;
	thread = sceKernelCreateThread(name, thread_trampoline, priority, stack_size, 0,
		core >= 0 && core < 3 ? masks[core] : 0, NULL);
	if (thread < 0)
		return -1;
	sceKernelStartThread(thread, sizeof(start), &start);
	return 0;
}

int vita_host_thread_start_priority(const char *name, void (*function)(void *), void *argument, int core, int priority)
{
	return vita_host_thread_start_stack(name, function, argument, core, priority, 1024 * 1024);
}

/* a kernel semaphore: no pthread data needed, so any thread may wait on it */
#define WAKE_MAXIMUM 8

int vita_host_wake_create(const char *name)
{
	return sceKernelCreateSema(name, 0, 0, WAKE_MAXIMUM, NULL);
}

int vita_host_wake_wait(int id, unsigned long timeout_us)
{
	SceUInt timeout = (SceUInt)timeout_us;
	int result = sceKernelWaitSema(id, 1, timeout_us ? &timeout : NULL);

	if (result == (int)SCE_KERNEL_ERROR_WAIT_TIMEOUT)
		return 1;
	return result < 0 ? result : 0;
}

int vita_host_wake_poll(int id)
{
	return sceKernelPollSema(id, 1) < 0;
}

void vita_host_wake_delete(int id)
{
	if (id >= 0)
		sceKernelDeleteSema(id);
}

void vita_host_wake_signal(int id)
{
	sceKernelSignalSema(id, 1);
}

void vita_host_thread_priority_set(int priority)
{
	if (priority >= 64 && priority <= 191)
		sceKernelChangeThreadPriority(sceKernelGetThreadId(), priority);
}

void vita_host_pin_current_thread(int core)
{
	static const int masks[3] = { 0x10000, 0x20000, 0x40000 };

	if (core >= 0 && core < 3)
		sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), masks[core]);
}

/* the Xbox window (vita_memory.c), which the renderer maps for the GPU */
void *vita_host_window(unsigned long *size);

void *vita_host_arena(unsigned long *size)
{
	return vita_host_window(size);
}

int vita_host_memory_window_made(void)
{
	unsigned long size;

	return vita_host_window(&size) != NULL;
}

int vita_host_thread_start(const char *name, void (*function)(void *), void *argument, int core)
{
	return vita_host_thread_start_priority(name, function, argument, core, 0x10000100);
}

void vita_host_sleep_us(unsigned long microseconds)
{
	sceKernelDelayThread((SceUInt)microseconds);
}

unsigned long long vita_host_time_us(void)
{
	return sceKernelGetProcessTimeWide();
}

unsigned long vita_host_thread_id(void)
{
	return (unsigned long)sceKernelGetThreadId();
}

void *vita_host_block_alloc(const char *name, unsigned long size, int *uid)
{
	SceUID block = sceKernelAllocMemBlock(name, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, (size + 0xFFF) & ~0xFFFUL, NULL);
	void *base = NULL;

	if (block < 0)
		return NULL;
	sceKernelGetMemBlockBase(block, &base);
	*uid = block;
	vita_host_memory_low_sample();
	return base;
}

void vita_host_block_free(int uid)
{
	if (uid >= 0)
		sceKernelFreeMemBlock(uid);
}

/* ---------- what the Halo 2 mode's level builder asks (the game's
port/linux/game/halo2/h2_build_heap.c, as Project Ark's Vita host answered) */

static void free_memory(SceKernelFreeMemorySizeInfo *info)
{
	memset(info, 0, sizeof(*info));
	info->size = sizeof(*info);
	sceKernelGetFreeMemorySize(info);
}

unsigned long vita_host_free_user_bytes(void)
{
	SceKernelFreeMemorySizeInfo info;

	free_memory(&info);
	return info.size_user > 0 ? (unsigned long)info.size_user : 0;
}

unsigned long vita_host_free_cdram_bytes(void)
{
	SceKernelFreeMemorySizeInfo info;

	free_memory(&info);
	return info.size_cdram > 0 ? (unsigned long)info.size_cdram : 0;
}

unsigned long vita_host_free_phycont_bytes(void)
{
	SceKernelFreeMemorySizeInfo info;

	free_memory(&info);
	return info.size_phycont > 0 ? (unsigned long)info.size_phycont : 0;
}

/* physically contiguous main memory, a pool beside user RAM (26 MB free on
the hardware), in whole megabytes; NULL: none */
void *vita_host_phycont_block_alloc(const char *name, unsigned long size, int *uid)
{
	SceUID block;
	void *base = NULL;

	if (!size)
		return NULL;
	size = (size + 0xFFFFFUL) & ~0xFFFFFUL;
	block = sceKernelAllocMemBlock(name, SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_RW, size, NULL);
	if (block < 0)
		return NULL;
	sceKernelGetMemBlockBase(block, &base);
	*uid = block;
	vita_host_memory_low_sample();
	return base;
}

/* video memory the CPU uses, in 256 KB steps; NULL: none */
void *vita_host_cdram_block_alloc(const char *name, unsigned long size, int *uid)
{
	SceUID block;
	void *base = NULL;

	if (!size)
		return NULL;
	size = (size + 0x3FFFFUL) & ~0x3FFFFUL;
	block = sceKernelAllocMemBlock(name, SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, size, NULL);
	if (block < 0)
		return NULL;
	sceKernelGetMemBlockBase(block, &base);
	*uid = block;
	vita_host_memory_low_sample();
	return base;
}

void vita_host_log_memory(const char *when)
{
	SceKernelFreeMemorySizeInfo info;
	char message[160];

	memset(&info, 0, sizeof(info));
	info.size = sizeof(info);
	sceKernelGetFreeMemorySize(&info);
	snprintf(message, sizeof(message), "vita: free memory %s: user %d KB, cdram %d KB, phycont %d KB", when,
		info.size_user / 1024, info.size_cdram / 1024, info.size_phycont / 1024);
	vita_host_log(message);
}

/* ---------- (debug) what a run's memory came to

HALO_MEMORY_LOW=1: the least free memory of each kind between two heartbeats,
sampled every 20 ms and at each block the modes take, in the heartbeat's
line. HALO_STACK_LOG=1: each thread's stack of 256 KB or more and how deep it
has been (each stack is painted as its thread is made: the first word that
is not the paint), and each memory block the program asks of the kernel.
HALO_MEMORY_HOLD_KB=user,cdram,phycont: blocks taken at start and never used,
for an emulator's run with the free memory a real Vita has. */
static volatile int memory_low_on;
static volatile int memory_low[3] = { 0x7FFFFFFF, 0x7FFFFFFF, 0x7FFFFFFF };

void vita_host_memory_low_sample(void)
{
	SceKernelFreeMemorySizeInfo info;
	int values[3], index;

	if (!memory_low_on)
		return;
	free_memory(&info);
	values[0] = info.size_user / 1024;
	values[1] = info.size_cdram / 1024;
	values[2] = info.size_phycont / 1024;
	for (index = 0; index < 3; index++)
	{
		int seen = __atomic_load_n(&memory_low[index], __ATOMIC_RELAXED);

		while (values[index] < seen &&
			!__atomic_compare_exchange_n(&memory_low[index], &seen, values[index], 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED))
			;
	}
}

/* (debug, HALO_HEAP_LEDGER: the game's h2_heap_ledger) the free memory of
each kind and the C heap at a moment the game names */
void vita_host_memory_ledger(const char *what)
{
	void platform_contiguous_report(unsigned long *in_use_kb, unsigned long *most_kb, unsigned long *lowest_any);
	SceKernelFreeMemorySizeInfo info;
	struct mallinfo heap = mallinfo();
	unsigned long in_use, most, lowest;
	char line[320];

	free_memory(&info);
	platform_contiguous_report(&in_use, &most, &lowest);
	snprintf(line, sizeof(line), "heap ledger (%s): free user %d KB, cdram %d KB, phycont %d KB; the C heap %d KB in use, "
		"%d KB freed inside its %d KB; the window's contiguous memory %lu KB in use", what, info.size_user / 1024,
		info.size_cdram / 1024, info.size_phycont / 1024, (int)(heap.uordblks / 1024), (int)(heap.fordblks / 1024),
		(int)(heap.arena / 1024), in_use);
	vita_host_log(line);
}

static void memory_low_thread(void *unused)
{
	(void)unused;
	for (;;)
	{
		vita_host_memory_low_sample();
		sceKernelDelayThread(20000);
	}
}

static void memory_hold(void)
{
	static const SceKernelMemBlockType types[3] = { SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,
		SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_RW };
	const char *setting = getenv("HALO_MEMORY_HOLD_KB");
	int index;

	for (index = 0; index < 3 && setting && *setting; index++)
	{
		char *end = NULL;
		unsigned long left = strtoul(setting, &end, 10) * 1024UL, step = 16UL << 20, held = 0;

		/* (in pieces: an emulator's pool may have no single piece that large) */
		while (left >= (1UL << 20))
		{
			unsigned long size = left < step ? left & ~0xFFFFFUL : step;

			if (sceKernelAllocMemBlock("held", types[index], size, NULL) >= 0)
			{
				left -= size;
				held += size;
			}
			else if (step > (1UL << 20))
				step >>= 1;
			else
				break;
		}
		{
			char message[96];

			snprintf(message, sizeof(message), "vita: HALO_MEMORY_HOLD_KB: %lu KB of kind %d held", held >> 10, index);
			vita_host_log(message);
		}
		setting = *end == ',' ? end + 1 : "";
	}
}

/* ---------- (debug) which of the program's static data a stretch of the run
wrote: vita_host_statics_mark sums every 64 bytes of .data and .bss,
vita_host_statics_diff writes the runs of 64 bytes whose sum changed since
to a file the caller opened ("offset size" lines, the offset from __data_start: a link map
names the tables). For finding what a level's make leaves in the program's
own tables. The sums are a 2.7 MB block made at the first mark */
extern char __data_start[], __bss_end__[];
enum { STATICS_GRANULE = 64 };
static unsigned int *statics_sums;

static unsigned int statics_sum(const unsigned char *bytes)
{
	const unsigned int *words = (const unsigned int *)(const void *)bytes;
	unsigned int sum = 2166136261U;
	int index;

	for (index = 0; index < STATICS_GRANULE / 4; index++)
		sum = (sum ^ words[index]) * 16777619U;
	return sum;
}

void vita_host_statics_mark(void)
{
	unsigned long count = (unsigned long)(__bss_end__ - __data_start) / STATICS_GRANULE, index;

	if (!statics_sums)
	{
		int uid = -1;

		statics_sums = vita_host_block_alloc("statics sums", count * sizeof(unsigned int), &uid);
		if (!statics_sums)
			statics_sums = vita_host_cdram_block_alloc("statics sums", count * sizeof(unsigned int), &uid);
	}
	for (index = 0; statics_sums && index < count; index++)
		statics_sums[index] = statics_sum((const unsigned char *)__data_start + index * STATICS_GRANULE);
}

void vita_host_statics_diff(void *opened, const char *path)
{
	unsigned long count = (unsigned long)(__bss_end__ - __data_start) / STATICS_GRANULE, index, first = 0, runs = 0, bytes = 0;
	FILE *file = statics_sums ? opened : NULL;
	char message[200];
	int open = 0;

	if (!file)
		return;
	fprintf(file, "# data 0x%08lx to 0x%08lx, %d bytes a sum\n", (unsigned long)(uintptr_t)__data_start,
		(unsigned long)(uintptr_t)__bss_end__, (int)STATICS_GRANULE);
	for (index = 0; index <= count; index++)
	{
		int changed = index < count &&
			statics_sums[index] != statics_sum((const unsigned char *)__data_start + index * STATICS_GRANULE);

		if (changed && !open)
			first = index;
		else if (!changed && open)
		{
			fprintf(file, "%lu %lu\n", first * STATICS_GRANULE, (index - first) * STATICS_GRANULE);
			runs++;
			bytes += (index - first) * STATICS_GRANULE;
		}
		open = changed;
	}
	snprintf(message, sizeof(message), "vita: static data written since the mark: %lu KB in %lu runs (%s)", bytes >> 10, runs, path);
	vita_host_log(message);
}

/* (debug) the whole of .data and .bss as they are now, to a file the caller opened: two runs' copies compared table
by table (by a link map) */
void vita_host_statics_dump(void *opened)
{
	FILE *file = opened;
	char message[160];
	size_t size = (size_t)(__bss_end__ - __data_start), done;

	if (!file)
		return;
	done = fwrite(__data_start, 1, size, file);
	snprintf(message, sizeof(message), "vita: static data dumped: %lu of %lu bytes from 0x%08lx", (unsigned long)done,
		(unsigned long)size, (unsigned long)(uintptr_t)__data_start);
	vita_host_log(message);
}

/* ---------- the log

halo.log, written through a thread of its own: three sceIoWrite calls a
line waited for the memory card, which the cache file thread's reads keep
busy for up to a second. A line is copied into a ring the log thread
empties; a line that says it crashes is written at once, with everything
before it. */

#define LOG_RING_SIZE (256 * 1024)
static char log_ring[LOG_RING_SIZE];
static volatile unsigned long log_head, log_tail;
static volatile int log_lock;
static SceUID log_file = -1, log_semaphore = -1;
static int log_thread_state; /* 0 none, 1 running, -1 could not start */

static void log_acquire(void)
{
	while (__atomic_load_n(&log_lock, __ATOMIC_RELAXED) || __atomic_exchange_n(&log_lock, 1, __ATOMIC_ACQUIRE))
		;
}

static void log_release(void)
{
	__atomic_store_n(&log_lock, 0, __ATOMIC_RELEASE);
}

static void log_drain(void)
{
	static volatile int draining;
	static char chunk[16 * 1024];

	while (__atomic_load_n(&draining, __ATOMIC_RELAXED) || __atomic_exchange_n(&draining, 1, __ATOMIC_ACQUIRE))
		sceKernelDelayThread(100);
	for (;;)
	{
		unsigned long length, start, first;

		log_acquire();
		length = log_tail - log_head;
		log_release();
		if (length > sizeof(chunk))
			length = sizeof(chunk);
		start = log_head % LOG_RING_SIZE;
		first = length < LOG_RING_SIZE - start ? length : LOG_RING_SIZE - start;
		memcpy(chunk, log_ring + start, first);
		memcpy(chunk + first, log_ring, length - first);
		log_acquire();
		log_head += length;
		log_release();
		if (!length)
			break;
		if (log_file >= 0)
		{
			unsigned long long before = sceKernelGetProcessTimeWide();

			sceIoWrite(log_file, chunk, length);
			if (sceKernelGetProcessTimeWide() - before > 500000ULL)
			{
				char note[96];

				snprintf(note, sizeof(note), "log: a write of %lu bytes took %llu ms", length,
					(sceKernelGetProcessTimeWide() - before) / 1000ULL);
				vita_host_udp_line(note);
			}
		}
	}
	__atomic_store_n(&draining, 0, __ATOMIC_RELEASE);
}

static int log_thread(SceSize arguments_size, void *arguments)
{
	(void)arguments_size;
	(void)arguments;
	for (;;)
	{
		sceKernelWaitSema(log_semaphore, 1, NULL);
		log_drain();
	}
	return 0;
}

void vita_host_log(const char *line)
{
	char text[1100];
	unsigned long long now = sceKernelGetProcessTimeWide();
	int length;
	int crashing = strstr(line, "crash") != NULL;

	if (log_file < 0)
		log_file = sceIoOpen(VITA_DATA_DIRECTORY "/halo.log", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
	length = snprintf(text, sizeof(text), "%7llu.%03llu %s\n", now / 1000000ULL, now / 1000ULL % 1000ULL, line);
	if (length < 0)
		return;
	if (length >= (int)sizeof(text))
	{
		length = sizeof(text) - 1;
		text[length - 1] = '\n';
	}
	sceClibPrintf("%s", text);
	if (log_thread_state == 0)
	{
		log_thread_state = -1;
		log_semaphore = sceKernelCreateSema("halo log", 0, 0, 0x7fffffff, NULL);
		if (log_semaphore >= 0)
		{
			SceUID thread = sceKernelCreateThread("halo log", log_thread, 0x10000100, 32 * 1024, 0, 0, NULL);

			if (thread >= 0 && sceKernelStartThread(thread, 0, NULL) >= 0)
				log_thread_state = 1;
		}
	}
	log_acquire();
	if (log_thread_state == 1 && !crashing && log_tail - log_head + (unsigned long)length <= LOG_RING_SIZE)
	{
		unsigned long start = log_tail % LOG_RING_SIZE;
		unsigned long first = (unsigned long)length < LOG_RING_SIZE - start ? (unsigned long)length : LOG_RING_SIZE - start;

		memcpy(log_ring + start, text, first);
		memcpy(log_ring, text + first, (unsigned long)length - first);
		log_tail += (unsigned long)length;
		log_release();
		sceKernelSignalSema(log_semaphore, 1);
		return;
	}
	log_release();
	log_drain();
	if (log_file >= 0)
		sceIoWrite(log_file, text, length);
}

/* the log written out at the end (exit()'s handlers) */
void vita_host_log_flush(void)
{
	log_drain();
}

static void log_flush_at_exit(void)
{
	vita_host_log("vita: the process is ending (exit)");
	log_drain();
}

/* a line written at once to events.txt (opened, written, closed): what must
reach the card even when the log's thread no longer runs */
static void event_line(const char *text)
{
	SceUID file = sceIoOpen(VITA_DATA_DIRECTORY "/events.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
	char line[200];
	unsigned long long now = sceKernelGetProcessTimeWide();
	int length = snprintf(line, sizeof(line), "%llu.%03llu %s\n", now / 1000000ULL, now / 1000ULL % 1000ULL, text);

	if (file >= 0)
	{
		sceIoWrite(file, line, length > 0 && length < (int)sizeof(line) ? length : (int)sizeof(line) - 1);
		sceIoClose(file);
	}
}

/* ---------- (debug) the file calls, to the UDP log (HALO_UDP_LOG): which
call a stall is in */
void vita_host_udp_line(const char *text);
static int udp_trace = -1;

static void file_trace(const char *call, const char *path, int result, unsigned long long started)
{
	char line[400];
	unsigned long long now = sceKernelGetProcessTimeWide();

	if (udp_trace < 0)
		udp_trace = getenv("HALO_UDP_LOG") != NULL;
	if (!udp_trace)
		return;
	snprintf(line, sizeof(line), "%llu.%03llu t%x %s %s -> %d (%llu us)", now / 1000000ULL, now / 1000ULL % 1000ULL,
		(unsigned)sceKernelGetThreadId(), call, path ? path : "", result, now - started);
	vita_host_udp_line(line);
}

static void file_trace_begin(const char *call, const char *path)
{
	char line[400];
	unsigned long long now = sceKernelGetProcessTimeWide();

	if (udp_trace < 0)
		udp_trace = getenv("HALO_UDP_LOG") != NULL;
	if (!udp_trace)
		return;
	snprintf(line, sizeof(line), "%llu.%03llu t%x %s %s ...", now / 1000000ULL, now / 1000ULL % 1000ULL,
		(unsigned)sceKernelGetThreadId(), call, path ? path : "");
	vita_host_udp_line(line);
}

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
FILE *__real_fopen(const char *path, const char *mode);
FILE *__wrap_fopen(const char *path, const char *mode)
{
	unsigned long long started = sceKernelGetProcessTimeWide();
	FILE *file;

	file_trace_begin("fopen", path);
	file = __real_fopen(path, mode);
	file_trace("fopen", path, file != NULL, started);
	/* a large file read through the C library: its buffer is 1 KB, and each
	refill is a read of the card of about 0.3 ms whatever its size - a Halo 3
	level's load read 62 MB that way (the player's map's tags, the kit's
	pack, the shared map's pages), 19 s of it. 32 KB a refill */
	if (file && mode && mode[0] == 'r' && !strchr(mode, '+'))
	{
		struct stat status;

		if (fstat(fileno(file), &status) == 0 && status.st_size >= 1024 * 1024)
			setvbuf(file, NULL, _IOFBF, 32 * 1024);
	}
	return file;
}

int __real_open(const char *path, int flags, int mode);
int __wrap_open(const char *path, int flags, int mode)
{
	unsigned long long started = sceKernelGetProcessTimeWide();
	int result;

	file_trace_begin("open", path);
	result = __real_open(path, flags, mode);
	file_trace("open", path, result, started);
	return result;
}

DIR *__real_opendir(const char *path);
DIR *__wrap_opendir(const char *path)
{
	unsigned long long started = sceKernelGetProcessTimeWide();
	DIR *result;

	file_trace_begin("opendir", path);
	result = __real_opendir(path);
	file_trace("opendir", path, result != NULL, started);
	return result;
}

int __real_stat(const char *path, struct stat *information);
int __wrap_stat(const char *path, struct stat *information)
{
	unsigned long long started = sceKernelGetProcessTimeWide();
	int result = __real_stat(path, information);

	file_trace("stat", path, result, started);
	return result;
}

/* exit and abort, wrapped (port/vita/build.py -Wl,--wrap): who ended the
process, in the log, before newlib's own end */
void __real_exit(int status) __attribute__((noreturn));
void __real_abort(void) __attribute__((noreturn));

void __wrap_exit(int status)
{
	char message[128];

	snprintf(message, sizeof(message), "vita: exit(%d) called from %p", status, __builtin_return_address(0));
	event_line(message);
	vita_host_log(message);
	__real_exit(status);
}

void __real__exit(int status) __attribute__((noreturn));

void __wrap__exit(int status)
{
	char message[128];

	snprintf(message, sizeof(message), "vita: _exit(%d) called from %p", status, __builtin_return_address(0));
	event_line(message);
	vita_host_log(message);
	log_drain();
	__real__exit(status);
}

/* (debug) the process ended by the kernel's call: who called it */
int __real_sceKernelExitProcess(int status);
int __wrap_sceKernelExitProcess(int status)
{
	char message[128];

	snprintf(message, sizeof(message), "vita: sceKernelExitProcess(%d) called from %p", status,
		__builtin_return_address(0));
	vita_host_udp_line(message);
	event_line(message);
	return __real_sceKernelExitProcess(status);
}

/* no processes of its own on the Vita: a fork is refused (the game's Steam
bridge and updater run helpers on the desktop) */
int __wrap_fork(void)
{
	char message[128];

	snprintf(message, sizeof(message), "vita: fork() refused, called from %p", __builtin_return_address(0));
	vita_host_log(message);
	return -1;
}

void __wrap_abort(void)
{
	char message[128];

	snprintf(message, sizeof(message), "vita: abort() called from %p: crashing for a dump", __builtin_return_address(0));
	event_line(message);
	vita_host_log(message);
	log_drain();
	*(volatile int *)0 = 0;
	__real_abort();
}

/* ---------- start-up */

/* env.txt: NAME=value lines set in the environment before the game reads
it (a test's switches); # starts a comment */
static void read_environment_file(void)
{
	FILE *file = fopen(VITA_DATA_DIRECTORY "/env.txt", "r");
	char line[512];

	if (!file)
		return;
	while (fgets(line, sizeof(line), file))
	{
		char *equals = strchr(line, '=');
		char *end = line + strlen(line);

		while (end > line && (end[-1] == '\n' || end[-1] == '\r' || end[-1] == ' '))
			*--end = 0;
		if (line[0] == '#' || !equals || equals == line)
			continue;
		*equals = 0;
		setenv(line, equals + 1, 1);
		{
			char message[600];

			snprintf(message, sizeof(message), "vita: env.txt: %s=%s", line, equals + 1);
			vita_host_log(message);
		}
	}
	fclose(file);
}

/* the game's heap in the Xbox window, carved so far (xbox_heap.c) */
size_t xbox_heap_used(void);

void vita_host_udp_line(const char *text);

/* the presents so far (d3d8_gxm.c sets it) */
volatile unsigned long vita_presented_frames;

/* 8 s without a present after the first few is logged; HALO_HANG_CRASH=1
makes it a deliberate crash, for a dump of every thread (the crash comes
first: a log write could block on whatever the hung thread holds) */
static void watchdog_thread(void *unused)
{
	unsigned long last = 0, same = 0;
	int crash = getenv("HALO_HANG_CRASH") && atoi(getenv("HALO_HANG_CRASH"));

	(void)unused;
	for (;;)
	{
		unsigned long now;

		sceKernelDelayThread(1000000);
		now = vita_presented_frames;
		if (now < 10)
			continue;
		same = now == last ? same + 1 : 0;
		last = now;
		if (same >= 8)
		{
			if (crash)
				*(volatile int *)0 = 0;
			vita_host_log("watchdog: 8 s without a present; HALO_HANG_CRASH=1 would crash for a dump");
			same = 0;
		}
	}
}

/* (debug) HALO_CRASH_AT=<seconds>: a deliberate crash then, for a dump of
every thread (what a quiet process is doing) */
static void tripwire_thread(void *argument)
{
	sceKernelDelayThread((SceUInt)(unsigned long)argument * 1000000U);
	*(volatile int *)0 = (int)vita_presented_frames;
}

/* (debug) every thread made, for the thread sampler (HALO_THREAD_SAMPLE):
sceKernelCreateThread wrapped (port/vita/build.py), pthread's too */
#define TRACKED_THREADS 96
static SceUID tracked_threads[TRACKED_THREADS];
static volatile int tracked_count;

SceUID __real_sceKernelCreateThread(const char *name, SceKernelThreadEntry entry, int priority, SceSize stack,
	SceUInt attributes, int affinity, const SceKernelThreadOptParam *options);
SceUID __wrap_sceKernelCreateThread(const char *name, SceKernelThreadEntry entry, int priority, SceSize stack,
	SceUInt attributes, int affinity, const SceKernelThreadOptParam *options)
{
	SceUID thread;
	int index;

	/* SDL's audio device thread (the game's mixer, dsound_sdl.c: 34-40% of a
	core in b30) is left to the kernel's choice of the three cores. It was
	pinned to the second core, beside the render worker, since the builds
	whose tick was the slowest thread (unpinned it took a share of the tick's
	core: 13-15 frames a second in the b30 fight, pinned 15-19). With the
	render worker the slowest thread it cost that thread its share: on the
	dev Vita b30's landing ran at 18-19 frames a second pinned there, 12 on
	the game thread's core, 8 on the tick's, and 24 unpinned (two runs; 23-25
	with two of the cores to choose from), the minutes after it 30-31 against
	32. HALO_AUDIO_CORE places it: 0-2 a core, 4-6 two cores (the first and
	second, the second and third, the first and third), -1 any (the default;
	3, the fourth core, is not this build's) */
	if (name && !strncmp(name, "SDLAudio", 8))
	{
		static const int masks[7] = { 0x10000, 0x20000, 0x40000, 0, 0x30000, 0x60000, 0x50000 };
		int core = getenv("HALO_AUDIO_CORE") ? atoi(getenv("HALO_AUDIO_CORE")) : -1;

		if (core >= 0 && core < 7 && masks[core])
			affinity = masks[core];
	}
	thread = __real_sceKernelCreateThread(name, entry, priority, stack, attributes, affinity, options);
	/* (debug, HALO_STACK_LOG) the stack painted before the thread starts, but
	for a page at each end: stacks_log reads how deep the thread has been */
	if (thread >= 0 && stack >= 256 * 1024 && getenv("HALO_STACK_LOG") && atoi(getenv("HALO_STACK_LOG")))
	{
		SceKernelThreadInfo info;

		memset(&info, 0, sizeof(info));
		info.size = sizeof(info);
		if (sceKernelGetThreadInfo(thread, &info) >= 0 && info.stack && info.stackSize >= 256 * 1024)
			memset((char *)info.stack + 4096, 0xA5, info.stackSize - 8192);
	}

	if (thread >= 0 && (index = __atomic_fetch_add(&tracked_count, 1, __ATOMIC_RELAXED)) < TRACKED_THREADS)
		tracked_threads[index] = thread;
	return thread;
}

/* (debug, HALO_MEMORY_LOW=2) every memory block asked of the kernel: its
name, kind and size (the libraries' too: the call is wrapped, build.py) */
SceUID __real_sceKernelAllocMemBlock(const char *name, SceKernelMemBlockType type, SceSize size, SceKernelAllocMemBlockOpt *options);
SceUID __wrap_sceKernelAllocMemBlock(const char *name, SceKernelMemBlockType type, SceSize size, SceKernelAllocMemBlockOpt *options)
{
	SceUID block = __real_sceKernelAllocMemBlock(name, type, size, options);

	if (memory_low_on >= 2 && size >= 64 * 1024 && (!name || strcmp(name, "h2_scratch")))
	{
		char message[128];

		snprintf(message, sizeof(message), "memory: block '%s' kind 0x%08x, %u KB: 0x%08x", name ? name : "", (unsigned)type,
			(unsigned)size >> 10, (unsigned)block);
		vita_host_log(message);
	}
	return block;
}

/* each thread's state, run time and priority, as UDP lines (HALO_UDP_LOG) */
static void thread_sample(void)
{
	char line[1400];
	int index, used = 0, count = tracked_count < TRACKED_THREADS ? tracked_count : TRACKED_THREADS;
	unsigned long long now = sceKernelGetProcessTimeWide();

	used = snprintf(line, sizeof(line), "%llu.%03llu threads:", now / 1000000ULL, now / 1000ULL % 1000ULL);
	for (index = 0; index < count && used < (int)sizeof(line) - 64; index++)
	{
		SceKernelThreadInfo info;

		memset(&info, 0, sizeof(info));
		info.size = sizeof(info);
		if (sceKernelGetThreadInfo(tracked_threads[index], &info) < 0)
			continue;
		used += snprintf(line + used, sizeof(line) - used, " [%.12s s%x p%d w%x r%llu]", info.name,
			(unsigned)info.status, info.currentPriority, (unsigned)info.waitType,
			(unsigned long long)info.runClocks / 1000ULL);
	}
	vita_host_udp_line(line);
}

/* (debug: a --vita-frame-split build's HALO_FRAME_TIMING lines) every
thread's run time a frame since the last report, the busiest first */
void vita_host_threads_report(unsigned long frames)
{
	static unsigned long long previous[TRACKED_THREADS];
	struct thread_run { char name[16]; unsigned long long run; } busy[TRACKED_THREADS];
	char line[1400];
	int index, count = tracked_count < TRACKED_THREADS ? tracked_count : TRACKED_THREADS, found = 0, used, i, j;

	if (!frames)
		return;
	for (index = 0; index < count; index++)
	{
		SceKernelThreadInfo info;
		unsigned long long run;

		memset(&info, 0, sizeof(info));
		info.size = sizeof(info);
		if (sceKernelGetThreadInfo(tracked_threads[index], &info) < 0)
			continue;
		run = info.runClocks >= previous[index] ? info.runClocks - previous[index] : 0;
		previous[index] = info.runClocks;
		snprintf(busy[found].name, sizeof(busy[found].name), "%s", info.name);
		busy[found++].run = run;
	}
	for (i = 1; i < found; i++)
		for (j = i; j > 0 && busy[j].run > busy[j - 1].run; j--)
		{
			struct thread_run swap = busy[j];

			busy[j] = busy[j - 1];
			busy[j - 1] = swap;
		}
	used = snprintf(line, sizeof(line), "threads (ms/frame, %lu frames):", frames);
	for (i = 0; i < found && used < (int)sizeof(line) - 40; i++)
	{
		if ((double)busy[i].run / 1000.0 / (double)frames < 0.05)
			break;
		used += snprintf(line + used, sizeof(line) - used, " %s %.2f%s", busy[i].name,
			(double)busy[i].run / 1000.0 / (double)frames, i + 1 < found ? "," : "");
	}
	vita_host_log(line);
}

static void sampler_thread(void *unused)
{
	(void)unused;
	for (;;)
	{
		sceKernelDelayThread(500000);
		thread_sample();
	}
}

/* The system's auto-suspend held off only while it must be. An application
that never ticks is suspended with the screen after the system's standby time
(on the dev Vita 14 s after it started, a map's load included, Nov 19); one
that ticks every second for as long as it runs never is, and a Vita left in a
menu drains its battery with the screen and Wi-Fi on. So the tick is given
only:
- while there is input (buttons, sticks, a finger coming down, a paired
  controller): the system's own standby time then runs from the last of it,
  as it does for any application;
- while a cutscene plays;
- while the game's thread is not reading the pad: the start, a level's load
  (at most AWAKE_STALL_MOST_US without a frame, so a hung program cannot keep
  the Vita awake for good);
- while some work has asked for it (vita_host_awake_hold: a copy, a send, a
  download).
Idle in a menu or paused with nobody at the buttons, nothing ticks and the
system dims the screen and suspends when its setting says. HALO_KEEP_AWAKE=1
is the old way (unattended test runs). */
#define AWAKE_INPUT_US 2000000ull
#define AWAKE_STALL_US 1500000ull
#define AWAKE_STALL_MOST_US (20ull * 60ull * 1000000ull)

extern volatile unsigned long long vita_host_last_input_us;
extern volatile unsigned long long vita_host_last_pad_read_us;
extern volatile unsigned long long vita_host_last_input_what;
extern volatile int vita_host_cutscene_playing;
static volatile int awake_holds;

/* work that must not be suspended under: on at its start, off at its end */
void vita_host_awake_hold(int on)
{
	if (on)
		__atomic_add_fetch(&awake_holds, 1, __ATOMIC_SEQ_CST);
	else if (awake_holds > 0)
		__atomic_sub_fetch(&awake_holds, 1, __ATOMIC_SEQ_CST);
}

/* why the tick is given now (a word for the log), or NULL: it is not */
static const char *awake_reason(unsigned long long now, unsigned long long started, int always)
{
	unsigned long long read = vita_host_last_pad_read_us;
	unsigned long long input = vita_host_last_input_us;

	if (always)
		return "HALO_KEEP_AWAKE";
	if (awake_holds > 0)
		return "work in progress";
	if (input && now - input < AWAKE_INPUT_US)
		return "input";
	if (now - (read ? read : started) >= AWAKE_STALL_US)
		return now - (read ? read : started) < AWAKE_STALL_MOST_US ? "the game's thread in a load" : NULL;
	return vita_host_cutscene_playing ? "a cutscene" : NULL;
}

static void awake_thread(void *unused)
{
	const char *setting = getenv("HALO_KEEP_AWAKE");
	int always = setting && atoi(setting);
	unsigned long long started = sceKernelGetProcessTimeWide();
	const char *last = "";
	unsigned int input_seconds = 0;

	(void)unused;
	for (;;)
	{
		const char *reason = awake_reason(sceKernelGetProcessTimeWide(), started, always);

		if (reason)
			sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
		/* (input that never stops is not a person: what it is, once a minute) */
		input_seconds = reason && !strcmp(reason, "input") ? input_seconds + 1 : 0;
		if (input_seconds && input_seconds % 60 == 0)
		{
			char message[160];
			unsigned long long what = vita_host_last_input_what;

			snprintf(message, sizeof(message), "awake: input for %u s without a pause: the pad's word 0x%08x%s, "
				"sticks %u %u %u %u", input_seconds, (unsigned int)(what >> 32) & 0x7FFFFFFFu,
				what >> 63 ? ", a touch" : "", (unsigned int)(what >> 24) & 255, (unsigned int)(what >> 16) & 255,
				(unsigned int)(what >> 8) & 255, (unsigned int)what & 255);
			vita_host_log(message);
		}
		/* (the log says each change but input's coming: its going is said) */
		if ((reason ? reason : "") != last && !(reason && !strcmp(reason, "input")))
		{
			char message[128];

			snprintf(message, sizeof(message), reason ? "awake: the system's standby held off: %s" :
				"awake: the system's standby left to its own setting", reason);
			vita_host_log(message);
			last = reason ? reason : "";
		}
		else if (reason && !strcmp(reason, "input"))
			last = "input";
		sceKernelDelayThread(1000000);
	}
}

/* (vita_setup.c) the first start's display memory, when it outlived them */
void vita_setup_display_release(void);

#ifdef VITA_PROFILE_RECORD
/* (configure.py --vita-pgo-record) the counts of the run so far, written once
at the HALO_PROFILE_FRAMESth frame, for llvm-profdata merge */
static void profile_write(void)
{
	unsigned long long __llvm_profile_get_size_for_buffer(void);
	int __llvm_profile_write_buffer(char *buffer);
	static int written;
	const char *frames = getenv("HALO_PROFILE_FRAMES");
	unsigned long size;
	char *buffer;
	FILE *file;

	if (written || !frames || vita_presented_frames < strtoul(frames, NULL, 10))
		return;
	written = 1;
	size = (unsigned long)__llvm_profile_get_size_for_buffer();
	buffer = malloc(size);
	if (!buffer || __llvm_profile_write_buffer(buffer) != 0)
		vita_host_log("profile: could not be made");
	else if ((file = fopen(VITA_DATA_DIRECTORY "/profile.profraw", "wb")) != NULL)
	{
		size = fwrite(buffer, 1, size, file) == size && !fclose(file) ? size : 0;
		vita_host_log(size ? "profile: written" : "profile: could not be written");
	}
	free(buffer);
}
#endif

/* (debug, HALO_STACK_LOG) the stacks of 256 KB and more: size and depth */
static void stacks_log(void)
{
	char line[900];
	int index, used = 0, count = tracked_count < TRACKED_THREADS ? tracked_count : TRACKED_THREADS;
	unsigned long total = 0;

	used = snprintf(line, sizeof(line), "stacks:");
	for (index = 0; index < count; index++)
	{
		SceKernelThreadInfo info;
		const unsigned int *word, *end;

		memset(&info, 0, sizeof(info));
		info.size = sizeof(info);
		if (sceKernelGetThreadInfo(tracked_threads[index], &info) < 0 || !info.stack)
			continue;
		total += (unsigned long)info.stackSize;
		if (info.stackSize < 256 * 1024)
			continue;
		word = (const unsigned int *)info.stack + 1024;
		end = (const unsigned int *)info.stack + info.stackSize / 4;
		/* (the deepest word written is the lowest: one word in 64 looked at) */
		while (word < end && *word == 0xA5A5A5A5U)
			word += 64;
		if (used < (int)sizeof(line) - 64)
			used += snprintf(line + used, sizeof(line) - used, " %s %lu/%lu KB", info.name,
				(unsigned long)((const char *)end - (const char *)word) >> 10, (unsigned long)info.stackSize >> 10);
	}
	snprintf(line + used, sizeof(line) - used, "; all %d threads' stacks %lu KB", count, total >> 10);
	vita_host_log(line);
}

/* (the game's xbox_memory.c) */
void platform_contiguous_report(unsigned long *in_use_kb, unsigned long *most_kb, unsigned long *lowest_any);

static void heartbeat_thread(void *unused)
{
	(void)unused;
#ifdef VITA_ALIGNMENT_CHECK
	{
		long alignment_check_self_test(void);

		vita_host_log(alignment_check_self_test() ? "alignment: self test, a report comes before this" : "alignment: ?");
	}
#endif
	if (getenv("HALO_CRASH_AT") && atoi(getenv("HALO_CRASH_AT")) > 0)
		vita_host_thread_start_priority("tripwire", tripwire_thread,
			(void *)(unsigned long)atoi(getenv("HALO_CRASH_AT")), -1, 64);
	for (;;)
	{
		char message[96];

		SceKernelFreeMemorySizeInfo info;
		static int period = -1;

		if (period < 0)
			period = getenv("HALO_HEARTBEAT_S") ? atoi(getenv("HALO_HEARTBEAT_S")) : 10;
		sceKernelDelayThread((SceUInt)(period > 0 ? period : 10) * 1000000U);
		memset(&info, 0, sizeof(info));
		info.size = sizeof(info);
		sceKernelGetFreeMemorySize(&info);
		snprintf(message, sizeof(message), "heartbeat: %lu frames presented; free user %d KB, cdram %d KB; "
			"the game's heap %u KB", vita_presented_frames, info.size_user / 1024, info.size_cdram / 1024,
			(unsigned int)(xbox_heap_used() >> 10));
#ifdef VITA_PROFILE_RECORD
		profile_write();
#endif
		vita_host_clocks_check();
		if (vita_presented_frames > 10)
			vita_setup_display_release();
		vita_host_udp_line(message);
		if (getenv("HALO_EVENTS"))
			event_line(message);
		vita_host_log(message);
		vita_file_times_report();
#ifdef HALO_HALO2
		{
			void h2_heap_ledger_detail(char const *what, int detail);

			h2_heap_ledger_detail("heartbeat", 1);
		}
#endif
		if (memory_low_on)
		{
			char line[160];

			snprintf(line, sizeof(line), "memory: the least free since the last line: user %d KB, cdram %d KB, phycont %d KB",
				__atomic_exchange_n(&memory_low[0], 0x7FFFFFFF, __ATOMIC_RELAXED),
				__atomic_exchange_n(&memory_low[1], 0x7FFFFFFF, __ATOMIC_RELAXED),
				__atomic_exchange_n(&memory_low[2], 0x7FFFFFFF, __ATOMIC_RELAXED));
			vita_host_log(line);
			{
				unsigned long in_use, most, lowest;

				platform_contiguous_report(&in_use, &most, &lowest);
				snprintf(line, sizeof(line), "memory: the window's contiguous memory: %lu KB in use, %lu KB at most, "
					"the lowest block placed top-down at 0x%08lx", in_use, most, lowest);
				vita_host_log(line);
			}
		}
		if (getenv("HALO_STACK_LOG") && atoi(getenv("HALO_STACK_LOG")))
			stacks_log();
	}
}

static void *game_pthread(void *unused)
{
	static char *arguments[] = { "halo", NULL };

	(void)unused;
	/* the game's thread on the first core (the render worker has the second,
	the tick the third: platform/d3d8_gxm.c, vita_platform.c). HALO_GAME_CORE
	(0-2, -1 any) places it elsewhere */
	vita_host_pin_current_thread(getenv("HALO_GAME_CORE") ? atoi(getenv("HALO_GAME_CORE")) : 0);
	vita_host_thread_start_stack("awake", awake_thread, NULL, -1, 64, 16 * 1024);
	if (vita_host_thread_start_stack("watchdog", watchdog_thread, NULL, -1, 64, SMALL_THREAD_STACK_SIZE) < 0)
		vita_host_log("watchdog: could not start");
	vita_host_thread_start_stack("heartbeat", heartbeat_thread, NULL, -1, 96, SMALL_THREAD_STACK_SIZE);
	if (getenv("HALO_THREAD_SAMPLE"))
		vita_host_thread_start_priority("sampler", sampler_thread, NULL, -1, 64);
	/* (debug) HALO_NO_GAME=1: the host alone, the game never started */
	if (getenv("HALO_NO_GAME") && atoi(getenv("HALO_NO_GAME")))
	{
		/* (HALO_NO_GAME=2: and the Xbox window given back) */
		if (atoi(getenv("HALO_NO_GAME")) == 2)
		{
			void vita_host_window_free(void);

			vita_host_window_free();
			vita_host_log_memory("with the window given back");
		}
		for (;;)
			sceKernelDelayThread(1000000);
	}
	return (void *)(intptr_t)halo_main(1, arguments);
}

/* stderr (the platform layer's log before its own is open) to stderr.txt,
before the platform layer's constructors (101 and up: the Xbox window's
reservation logs from there) */
void vita_host_stderr_open(void)
{
	static int opened;

	if (opened)
		return;
	opened = 1;
	sceIoMkdir(VITA_DATA_DIRECTORY, 0777);
	sceIoMkdir(VITA_DATA_DIRECTORY "/logs", 0777);
	if (freopen(VITA_DATA_DIRECTORY "/stderr.txt", "w", stderr))
		setvbuf(stderr, NULL, _IONBF, 0);
	/* (the platform layer's log, debug.txt in the logs folder, from its
	first line: the Xbox window's, which a constructor logs before main) */
	setenv("HALO_LOG_ROOT", VITA_DATA_DIRECTORY "/logs", 0);
}

/* (the link does not sort the constructors by priority: the Xbox window's
reservation opens it too, vita_memory.c) */
__attribute__((constructor(100)))
static void stderr_early(void)
{
	vita_host_stderr_open();
}

/* the first start's screens and the updater's hooks (vita_setup.c) */
void console_setup_start(void);
void console_setup_after_data(const char *data_root);
int vita_setup_maps(void);
void vita_setup_folder_asked(void);

/* the game folder chosen (host/vita_folder.c: the player's choice, else the
first card with game files) and handed to the game: its data root, and -
when the folder is not the data folder on ux0: - where the settings stay
and where the Xbox's cache drives go (the port's port_config.c and
xbox_files.c overrides). The saves and the logs stay in the data folder
whatever is chosen. env.txt's test switches: HALO_GAME_FOLDER (auto, ux0,
uma0, imc0: in place of the player's choice) and HALO_FOLDER_ABSENT
("uma0,imc0": cards taken as not mounted). Called again when the GAME
FOLDER screen changed the choice, before anything has read the folder */
void vita_host_game_folder_choose(void)
{
	static int root_set;
	const char *asked = getenv("HALO_GAME_FOLDER");
	char why[320], message[480];

	vita_folder_absent_set(getenv("HALO_FOLDER_ABSENT"));
	vita_folder_start(asked && *asked ? vita_folder_choice_parse(asked) : -1, why, sizeof(why));
	snprintf(message, sizeof(message), "vita: game folder %s: %s", vita_folder(), why);
	vita_host_log(message);
	/* (env.txt's own data root is left alone) */
	if (!root_set && getenv("HALO_DATA_ROOT") && *getenv("HALO_DATA_ROOT"))
		return;
	root_set = 1;
	setenv("HALO_DATA_ROOT", vita_folder(), 1);
	if (vita_folder_is_home())
	{
		unsetenv("HALO_CONFIG_ROOT");
		unsetenv("HALO_CACHE_DRIVES_ROOT");
	}
	else
	{
		setenv("HALO_CONFIG_ROOT", VITA_DATA_DIRECTORY, 1);
		setenv("HALO_CACHE_DRIVES_ROOT", vita_folder(), 1);
	}
}

int main(int argc, char **argv)
{
	SceAppUtilInitParam init;
	SceAppUtilBootParam boot;
	char message[256];

	(void)argc;
	(void)argv;
	sceIoMkdir(VITA_DATA_DIRECTORY, 0777);
	sceIoMkdir(VITA_DATA_DIRECTORY "/saves", 0777);
	sceIoMkdir(VITA_DATA_DIRECTORY "/logs", 0777);
	/* an updated program on the card is started in this one's place, before
	anything else is done (host/vita_update.c) */
	{
		char program[256];

		if (vita_update_boot_step(program, sizeof(program)))
			vita_update_chain(program);
	}
	/* the last run's log is kept (a crash leaves no other trace) */
	sceIoRemove(VITA_DATA_DIRECTORY "/halo-prev.log");
	sceIoRemove(VITA_DATA_DIRECTORY "/events.txt");
	sceIoRename(VITA_DATA_DIRECTORY "/halo.log", VITA_DATA_DIRECTORY "/halo-prev.log");
	atexit(log_flush_at_exit);
	snprintf(message, sizeof(message), "vita: Warthog for Vita %s (game %s) starting, realtime %ld", HALO_VITA_VERSION, HALO_VERSION,
		(long)time(NULL));
	vita_host_log(message);
	vita_update_boot_log();
	vita_host_log(vita_host_window_report());
	{
		void *probe = malloc(16);

		snprintf(message, sizeof(message), "vita: C heap %u MB, a block of it at %p", _newlib_heap_size_user >> 20, probe);
		vita_host_log(message);
		free(probe);
	}
	vita_host_log_memory("at start");

	memset(&init, 0, sizeof(init));
	memset(&boot, 0, sizeof(boot));
	sceAppUtilInit(&init, &boot);
	/* the clocks the game needs as floors, raised to (vita_clocks.c) */
	vita_host_clocks_start();

	setenv("HALO_SAVE_ROOT", VITA_DATA_DIRECTORY "/saves", 0);
	setenv("HALO_LOG_ROOT", VITA_DATA_DIRECTORY "/logs", 0);
	/* the Vita's 16:9 screen: 480 lines of 848 columns */
	setenv("HALO_DISPLAY_WIDTH", "848", 0);
	read_environment_file();
	/* the game folder (vita_folder.h): the data folder, or its like on
	uma0: or imc0:, and the game's data root (env.txt's HALO_DATA_ROOT goes
	first, as before) */
	vita_host_game_folder_choose();
	memory_hold();
	if (getenv("HALO_MEMORY_LOW") && atoi(getenv("HALO_MEMORY_LOW")))
	{
		memory_low_on = atoi(getenv("HALO_MEMORY_LOW"));
		vita_host_thread_start_stack("memory low", memory_low_thread, NULL, -1, 64, 16 * 1024);
	}
	vita_host_fourth_core_probe();
#ifdef VITA_GAME_LIST
	{
		/* HTTPS for the game list and the Delta Guide (vita_https.c) */
		void vita_host_https_start(void);

		vita_host_https_start();
	}
#endif
	/* (debug) the folder a test's screenshots go to (debug.screenshot_directory) */
	if (getenv("HALO_SCREENSHOT_DIR") && *getenv("HALO_SCREENSHOT_DIR"))
		sceIoMkdir(getenv("HALO_SCREENSHOT_DIR"), 0777);
	/* the maps: maps/ in the data folder; else the first start's screens
	(host/vita_setup.c) find the player's game files on the card and offer
	them: another app's maps folder read where it is (HALO_MAPS_ROOT, the
	port's xbox_files.c override: the release's for a dev build, Halo CE
	Vita's, Project Ark's), or a disc image's maps copied in. env.txt's
	HALO_MAPS_ROOT goes first */
	console_setup_start();
	vita_setup_folder_asked();
	if (!getenv("HALO_MAPS_ROOT") || !*getenv("HALO_MAPS_ROOT"))
		vita_setup_maps();
	if (getenv("HALO_MAPS_ROOT") && *getenv("HALO_MAPS_ROOT"))
		snprintf(message, sizeof(message), "vita: maps from %s", getenv("HALO_MAPS_ROOT"));
	else
		snprintf(message, sizeof(message), "vita: maps from %s/maps", vita_folder());
	vita_host_log(message);
	console_setup_after_data(vita_folder());
	{
		/* the card's free space, for whoever reads the log before putting a
		large file there (a level's files, a test's): ux0:, and the game
		folder's card when that is another */
		const char *devices[2] = { "ux0:", vita_folder_is_home() ? NULL : vita_folder_device() };
		int index;

		for (index = 0; index < 2 && devices[index]; index++)
		{
			uint64_t maximum = 0, free_bytes = 0;

			if (sceAppMgrGetDevInfo(devices[index], &maximum, &free_bytes) >= 0 && maximum)
			{
				snprintf(message, sizeof(message), "vita: the card (%s): %lu MB free of %lu MB", devices[index],
					(unsigned long)(free_bytes >> 20), (unsigned long)(maximum >> 20));
				vita_host_log(message);
			}
		}
	}
	snprintf(message, sizeof(message), "vita: arm %d MHz, bus %d MHz, gpu %d MHz, xbar %d MHz",
		scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency(),
		scePowerGetGpuXbarClockFrequency());
	vita_host_log(message);
	{
		/* (a pthread: the game's waits are pthread condition variables,
		which a thread the kernel made without pthread's own data does not
		take - halo_cond.h) */
		pthread_t thread;
		pthread_attr_t attributes;
		void *result = NULL;
		int status = 0;

		pthread_attr_init(&attributes);
		pthread_attr_setstacksize(&attributes, GAME_THREAD_STACK_SIZE);
		if (pthread_create(&thread, &attributes, game_pthread, NULL) != 0)
		{
			static char *arguments[] = { "halo", NULL };

			vita_host_log("vita: cannot create the game thread");
			status = halo_main(1, arguments);
		}
		else
		{
			pthread_join(thread, &result);
			status = (int)(intptr_t)result;
		}
		snprintf(message, sizeof(message), "vita: the game ended (%d)", status);
		vita_host_log(message);
		log_drain();
		sceKernelExitProcess(status);
	}
	return 0;
}
