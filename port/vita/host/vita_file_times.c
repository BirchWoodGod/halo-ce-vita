/*
VITA_FILE_TIMES.C

(a test build, configure.py --vita-test-runs) HALO_FILE_TIMES=1 in env.txt:
the card's files by path - opens, status asks, reads and writes, their bytes
and the time each took on the calling thread - written to halo.log with each
heartbeat ("files:" lines, the paths with anything since the last). What a
load reads and how long the card takes, and what a game asks of the card
while it plays (a file opened every tick shows here and nowhere else: the
emulator's files cost nothing).

The system's file calls are wrapped at the link (port/vita/build.py); with
the setting off each wrapper is a test of one flag.
*/

#include <psp2/kernel/processmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vita_host.h"

#ifdef VITA_FILE_TIMES

enum
{
	FILE_TIMES_PATHS = 128,
	FILE_TIMES_PATH_LENGTH = 72,
	FILE_TIMES_OPEN = 96,
	FILE_TIMES_LINES = 48
};

static struct
{
	char path[FILE_TIMES_PATH_LENGTH];
	unsigned long opens, stats, reads, writes;
	unsigned long long read_bytes, write_bytes;
	unsigned long long open_us, stat_us, read_us, write_us;
} file_times[FILE_TIMES_PATHS];
static struct
{
	SceUID file;
	int slot;
} file_times_open[FILE_TIMES_OPEN];
static int file_times_on = -1;
static volatile long file_times_lock;
static unsigned long file_times_unlisted;

/* (env.txt is itself a file read at the start: the setting is looked for
again until it is found or the first seconds are over) */
static int file_times_wanted(void)
{
	if (file_times_on < 0)
	{
		const char *setting = getenv("HALO_FILE_TIMES");

		if (setting)
			file_times_on = atoi(setting) > 0;
		else if (sceKernelGetProcessTimeWide() > 5000000ull)
			file_times_on = 0;
		return setting && atoi(setting) > 0;
	}
	return file_times_on;
}

static void file_times_take(void)
{
	while (__sync_lock_test_and_set(&file_times_lock, 1))
		;
}

static void file_times_release(void)
{
	__sync_lock_release(&file_times_lock);
}

/* the path's slot (its last characters name it), made if there is room; -1
with none (file_times_lock held) */
static int file_times_slot(const char *path)
{
	size_t length = path ? strlen(path) : 0;
	const char *name = length >= FILE_TIMES_PATH_LENGTH ? path + length - (FILE_TIMES_PATH_LENGTH - 1) : path;
	int index;

	if (!name)
		return -1;
	for (index = 0; index < FILE_TIMES_PATHS; index++)
		if (file_times[index].path[0] && !strcmp(file_times[index].path, name))
			return index;
	for (index = 0; index < FILE_TIMES_PATHS; index++)
	{
		if (!file_times[index].path[0])
		{
			snprintf(file_times[index].path, sizeof(file_times[index].path), "%s", name);
			return index;
		}
	}
	file_times_unlisted++;
	return -1;
}

static int file_times_slot_of(SceUID file)
{
	int index;

	for (index = 0; index < FILE_TIMES_OPEN; index++)
		if (file_times_open[index].file == file && file_times_open[index].slot >= 0 && file > 0)
			return file_times_open[index].slot;
	return -1;
}

SceUID __real_sceIoOpen(const char *path, int flags, SceMode mode);
SceUID __wrap_sceIoOpen(const char *path, int flags, SceMode mode)
{
	unsigned long long started;
	SceUID file;
	int slot, index;

	if (!file_times_wanted())
		return __real_sceIoOpen(path, flags, mode);
	started = sceKernelGetProcessTimeWide();
	file = __real_sceIoOpen(path, flags, mode);
	file_times_take();
	slot = file_times_slot(path);
	if (slot >= 0)
	{
		file_times[slot].opens++;
		file_times[slot].open_us += sceKernelGetProcessTimeWide() - started;
		if (file > 0)
		{
			for (index = 0; index < FILE_TIMES_OPEN; index++)
				if (file_times_open[index].file <= 0)
				{
					file_times_open[index].file = file;
					file_times_open[index].slot = slot;
					break;
				}
		}
	}
	file_times_release();
	return file;
}

int __real_sceIoClose(SceUID file);
int __wrap_sceIoClose(SceUID file)
{
	if (file_times_wanted())
	{
		int index;

		file_times_take();
		for (index = 0; index < FILE_TIMES_OPEN; index++)
			if (file_times_open[index].file == file)
				file_times_open[index].file = 0;
		file_times_release();
	}
	return __real_sceIoClose(file);
}

int __real_sceIoGetstat(const char *path, SceIoStat *status);
int __wrap_sceIoGetstat(const char *path, SceIoStat *status)
{
	unsigned long long started;
	int result, slot;

	if (!file_times_wanted())
		return __real_sceIoGetstat(path, status);
	started = sceKernelGetProcessTimeWide();
	result = __real_sceIoGetstat(path, status);
	file_times_take();
	slot = file_times_slot(path);
	if (slot >= 0)
	{
		file_times[slot].stats++;
		file_times[slot].stat_us += sceKernelGetProcessTimeWide() - started;
	}
	file_times_release();
	return result;
}

static void file_times_read(SceUID file, int result, unsigned long long started)
{
	int slot;

	file_times_take();
	slot = file_times_slot_of(file);
	if (slot >= 0)
	{
		file_times[slot].reads++;
		file_times[slot].read_us += sceKernelGetProcessTimeWide() - started;
		if (result > 0)
			file_times[slot].read_bytes += (unsigned long long)result;
	}
	file_times_release();
}

static void file_times_write(SceUID file, int result, unsigned long long started)
{
	int slot;

	file_times_take();
	slot = file_times_slot_of(file);
	if (slot >= 0)
	{
		file_times[slot].writes++;
		file_times[slot].write_us += sceKernelGetProcessTimeWide() - started;
		if (result > 0)
			file_times[slot].write_bytes += (unsigned long long)result;
	}
	file_times_release();
}

int __real_sceIoRead(SceUID file, void *data, SceSize size);
int __wrap_sceIoRead(SceUID file, void *data, SceSize size)
{
	unsigned long long started;
	int result;

	if (!file_times_wanted())
		return __real_sceIoRead(file, data, size);
	started = sceKernelGetProcessTimeWide();
	result = __real_sceIoRead(file, data, size);
	file_times_read(file, result, started);
	return result;
}

int __real_sceIoPread(SceUID file, void *data, SceSize size, SceOff offset);
int __wrap_sceIoPread(SceUID file, void *data, SceSize size, SceOff offset)
{
	unsigned long long started;
	int result;

	if (!file_times_wanted())
		return __real_sceIoPread(file, data, size, offset);
	started = sceKernelGetProcessTimeWide();
	result = __real_sceIoPread(file, data, size, offset);
	file_times_read(file, result, started);
	return result;
}

int __real_sceIoWrite(SceUID file, const void *data, SceSize size);
int __wrap_sceIoWrite(SceUID file, const void *data, SceSize size)
{
	unsigned long long started;
	int result;

	if (!file_times_wanted())
		return __real_sceIoWrite(file, data, size);
	started = sceKernelGetProcessTimeWide();
	result = __real_sceIoWrite(file, data, size);
	file_times_write(file, result, started);
	return result;
}

int __real_sceIoPwrite(SceUID file, const void *data, SceSize size, SceOff offset);
int __wrap_sceIoPwrite(SceUID file, const void *data, SceSize size, SceOff offset)
{
	unsigned long long started;
	int result;

	if (!file_times_wanted())
		return __real_sceIoPwrite(file, data, size, offset);
	started = sceKernelGetProcessTimeWide();
	result = __real_sceIoPwrite(file, data, size, offset);
	file_times_write(file, result, started);
	return result;
}

/* with each heartbeat (vita_main.c): the paths with anything since the last,
the costliest first, and the counts start again. The log's own file is left
out (this report's lines would keep it in every one) */
void vita_file_times_report(void)
{
	static char line[320];
	int shown;
	unsigned long long all_us = 0;
	unsigned long calls = 0;

	if (!file_times_wanted())
		return;
	for (shown = 0; shown < FILE_TIMES_LINES; shown++)
	{
		int index, best = -1;
		unsigned long long best_us = 0;

		file_times_take();
		for (index = 0; index < FILE_TIMES_PATHS; index++)
		{
			unsigned long long us = file_times[index].open_us + file_times[index].stat_us + file_times[index].read_us +
				file_times[index].write_us;
			unsigned long count = file_times[index].opens + file_times[index].stats + file_times[index].reads +
				file_times[index].writes;

			if (file_times[index].path[0] && count && (best < 0 || us > best_us) && !strstr(file_times[index].path, "halo.log"))
			{
				best = index;
				best_us = us;
			}
		}
		if (best >= 0)
		{
			snprintf(line, sizeof(line), "files: %s: opens %lu (%.1f ms), status %lu (%.1f ms), reads %lu, %llu KB (%.1f ms), "
				"writes %lu, %llu KB (%.1f ms)", file_times[best].path, file_times[best].opens,
				(double)file_times[best].open_us / 1000.0, file_times[best].stats, (double)file_times[best].stat_us / 1000.0,
				file_times[best].reads, file_times[best].read_bytes >> 10, (double)file_times[best].read_us / 1000.0,
				file_times[best].writes, file_times[best].write_bytes >> 10, (double)file_times[best].write_us / 1000.0);
			all_us += best_us;
			calls += file_times[best].opens + file_times[best].stats + file_times[best].reads + file_times[best].writes;
			file_times[best].opens = file_times[best].stats = file_times[best].reads = file_times[best].writes = 0;
			file_times[best].read_bytes = file_times[best].write_bytes = 0;
			file_times[best].open_us = file_times[best].stat_us = file_times[best].read_us = file_times[best].write_us = 0;
		}
		file_times_release();
		if (best < 0)
			break;
		vita_host_log(line);
	}
	/* (the slots with nothing counted and no file open are free again: a
	menu's hundreds of files would fill the table before a level's) */
	{
		int index, open;

		file_times_take();
		for (index = 0; index < FILE_TIMES_PATHS; index++)
		{
			int held = 0;

			if (!file_times[index].path[0] || file_times[index].opens || file_times[index].stats || file_times[index].reads ||
				file_times[index].writes)
			{
				continue;
			}
			for (open = 0; open < FILE_TIMES_OPEN; open++)
				held = held || (file_times_open[open].file > 0 && file_times_open[open].slot == index);
			if (!held)
				file_times[index].path[0] = 0;
		}
		file_times_release();
	}
	if (shown)
	{
		snprintf(line, sizeof(line), "files: %d paths, %lu calls, %.1f ms in all since the last heartbeat%s", shown, calls,
			(double)all_us / 1000.0, file_times_unlisted ? " (more paths than the table holds: some not counted)" : "");
		vita_host_log(line);
	}
}

#else

void vita_file_times_report(void)
{
}

#endif
