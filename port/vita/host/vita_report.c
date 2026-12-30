/*
VITA_REPORT.C

Save report (vita_report.h): the Guide's SAVE REPORT row and the settings'
(the game's HALO_CONSOLE_PORT_REPORT hooks, and console_port_screen's
"report" in vita_setup.c) write report-<date>-<time> in the data folder on
a thread of its own, as a crash dump is tens of megabytes; the Guide then
says where it is.

From Halo CE Vita 1.1.3's Save report (its port/vita/host/vita_settings.c,
report_thread and report_start), with Warthog's files, the secrets taken
out of the text (vita_report_files.c) and a limit on its size.
*/

#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/appmgr.h>
#include <psp2/rtc.h>

#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "vita_host.h"
#include "vita_report.h"
#include "vita_version.h"

/* where the system leaves a crash's dump */
#define DUMP_DIRECTORY "ux0:data"

#ifndef VITA_PROGRAM_GAMES
#define VITA_PROGRAM_GAMES 1
#endif
#ifndef VITA_BUILD_NUMBER
#define VITA_BUILD_NUMBER 0
#endif
#ifndef VITA_TITLE_ID
#define VITA_TITLE_ID "unknown"
#endif

enum
{
	REPORT_NONE,
	REPORT_SAVING,
	REPORT_SAVED,
	REPORT_FAILED,
	/* the thread's stack: the copies' buffers are static */
	REPORT_STACK_SIZE = 64 * 1024,
	REPORT_PRIORITY = 160,
};

/* the report's text files: the name in the report, the file in the data
folder, and whether only its lines that set something are kept */
static const struct
{
	const char *name, *file;
	int settings;
} report_files[] = {
	{ "halo.log", "halo.log", 0 },
	{ "halo-prev.log", "halo-prev.log", 0 },
	{ "stderr.txt", "stderr.txt", 0 },
	{ "debug.txt", "logs/debug.txt", 0 },
	{ "events.txt", "events.txt", 0 },
	{ "config.toml", "config.toml", 1 },
	{ "env.txt", "env.txt", 0 },
};
#define NUMBER_OF_REPORT_FILES ((int)(sizeof(report_files) / sizeof(*report_files)))

static volatile int report_state;
/* the folder's name, and what the Guide says once it is done (two
sentences when the report has a crash dump: vita_report_saved_line) */
static char report_name[40], report_line[280];

/* the game this run plays: env.txt's or CHOOSE A GAME's HALO_PACK_MENUS
names Halo 2 or Halo 3 */
static const char *game_played(void)
{
	const char *pack = getenv("HALO_PACK_MENUS");

	return pack && !strncmp(pack, "halo3", 5) ? "Halo 3" : pack && !strncmp(pack, "halo2", 5) ? "Halo 2" :
		"Halo: Combat Evolved";
}

static void report_thread(void *argument)
{
	const char *data = vita_host_data_directory();
	SceKernelFreeMemorySizeInfo memory;
	struct mallinfo heap = mallinfo();
	uint64_t maximum = 0, free_bytes = 0;
	char folder[160], from[320], to[320], dump[128], line[320];
	long long dump_bytes = 0, total = 0;
	int index, files = 0, failed = 0, dump_copied = 0;
	FILE *summary;

	(void)argument;
	/* (the log as it is now, not as its writer's thread last left it) */
	vita_host_log_flush();
	memset(&memory, 0, sizeof(memory));
	memory.size = sizeof(memory);
	sceKernelGetFreeMemorySize(&memory);
	sceAppMgrGetDevInfo("ux0:", &maximum, &free_bytes);
	snprintf(folder, sizeof(folder), "%s/%s", data, report_name);
	mkdir(folder, 0777);
	snprintf(to, sizeof(to), "%s/report.txt", folder);
	summary = fopen(to, "w");
	if (!summary)
	{
		snprintf(report_line, sizeof(report_line), "The card would not take the folder %s.", report_name);
		vita_host_log("report: the report's folder could not be written");
		__atomic_store_n(&report_state, REPORT_FAILED, __ATOMIC_RELEASE);
		return;
	}
	fprintf(summary, "Warthog Vita report %s\n", report_name + 7);
	fprintf(summary, "version: %s\nbuild: %d\ntitle: %s\ndata folder: %s\n", HALO_VITA_VERSION, VITA_BUILD_NUMBER,
		VITA_TITLE_ID, data);
	fprintf(summary, "game: %s (this program plays:%s%s%s)\n", game_played(),
		(VITA_PROGRAM_GAMES & 1) ? " Halo: Combat Evolved" : "", (VITA_PROGRAM_GAMES & 2) ? " Halo 2" : "",
		(VITA_PROGRAM_GAMES & 4) ? " Halo 3" : "");
	fprintf(summary, "free memory: user %d KB, cdram %d KB, phycont %d KB; C heap %d KB used of %d KB\n",
		memory.size_user / 1024, memory.size_cdram / 1024, memory.size_phycont / 1024, (int)(heap.uordblks / 1024),
		(int)(heap.arena / 1024));
	fprintf(summary, "card (ux0:): %lu MB free of %lu MB\n", (unsigned long)(free_bytes >> 20),
		(unsigned long)(maximum >> 20));
	fprintf(summary, "\nfiles (text: secrets and public network addresses taken out; a log's last %d KB at most):\n",
		VITA_REPORT_TEXT_MOST / 1024);
	for (index = 0; index < NUMBER_OF_REPORT_FILES; index++)
	{
		long written;

		snprintf(from, sizeof(from), "%s/%s", data, report_files[index].file);
		snprintf(to, sizeof(to), "%s/%s", folder, report_files[index].name);
		written = vita_report_copy_text(from, to, VITA_REPORT_TEXT_MOST, report_files[index].settings);
		if (written >= 0)
		{
			files++;
			total += written;
			fprintf(summary, "  %s: %ld bytes%s\n", report_files[index].name, written,
				report_files[index].settings ? " (the settings that are set)" : "");
		}
		else
		{
			failed += written == VITA_REPORT_NOT_WRITTEN;
			fprintf(summary, "  %s: %s\n", report_files[index].name,
				written == VITA_REPORT_ABSENT ? "not on the card" : "could not be written");
		}
	}
	/* the newest crash dump, whole, if it is not too large and the card
	keeps room after it */
	if (!vita_report_newest_dump(DUMP_DIRECTORY, dump, (int)sizeof(dump), &dump_bytes))
		fprintf(summary, "  crash dump: none in %s\n", DUMP_DIRECTORY);
	else if (dump_bytes > VITA_REPORT_DUMP_MOST)
		fprintf(summary, "  crash dump: %s/%s left there: %lu MB, more than a report takes (%d MB)\n", DUMP_DIRECTORY,
			dump, (unsigned long)(dump_bytes >> 20), VITA_REPORT_DUMP_MOST >> 20);
	else if (maximum && free_bytes < (uint64_t)dump_bytes + VITA_REPORT_SPACE_KEPT)
		fprintf(summary, "  crash dump: %s/%s left there: the card has no room for a copy\n", DUMP_DIRECTORY, dump);
	else
	{
		long written;

		snprintf(from, sizeof(from), "%s/%s", DUMP_DIRECTORY, dump);
		snprintf(to, sizeof(to), "%s/%s", folder, dump);
		written = vita_report_copy_whole(from, to, VITA_REPORT_DUMP_MOST);
		if (written >= 0)
		{
			files++;
			total += written;
			dump_copied = 1;
			fprintf(summary, "  %s: %ld bytes (the newest crash dump, as the system wrote it)\n", dump, written);
		}
		else
		{
			failed++;
			fprintf(summary, "  crash dump: %s/%s could not be copied\n", DUMP_DIRECTORY, dump);
		}
	}
	/* (said before the folder is shared: the dump is not cleaned as the
	text files are) */
	if (dump_copied)
		fprintf(summary, "\nThis folder includes the newest crash dump, %s.\n"
			"It is a raw memory image that is not scrubbed: unlike the text files, it can hold\n"
			"names, network addresses and keys that were in the game's memory.\n"
			"Leave that file out if you do not want to share them.\n", dump);
	fprintf(summary, "\nnot in a report: saves, profiles, maps, the Delta identity, the updater's files.\n");
	if (fclose(summary) != 0)
		failed++;
	snprintf(line, sizeof(line), "report: saved to %s (%d files, %lu KB%s%s)", folder, files,
		(unsigned long)(total / 1024), dump_copied ? ", with the newest crash dump" : "",
		failed ? "; some could not be written" : "");
	vita_host_log(line);
	if (!files)
		snprintf(report_line, sizeof(report_line), "The card would not take the report. Is it full?");
	else
		/* (short: the Guide's toast shows one line of about 80 letters) */
		vita_report_saved_line(report_line, (int)sizeof(report_line), report_name, data, dump_copied);
	__atomic_store_n(&report_state, files ? REPORT_SAVED : REPORT_FAILED, __ATOMIC_RELEASE);
}

int console_port_report_start(void)
{
	SceDateTime time;
	uint64_t maximum = 0, free_bytes = 0;

	if (__atomic_load_n(&report_state, __ATOMIC_ACQUIRE) == REPORT_SAVING)
		return 1;
	memset(&time, 0, sizeof(time));
	sceRtcGetCurrentClockLocalTime(&time);
	snprintf(report_name, sizeof(report_name), "report-%04u%02u%02u-%02u%02u%02u", (unsigned)time.year,
		(unsigned)time.month, (unsigned)time.day, (unsigned)time.hour, (unsigned)time.minute, (unsigned)time.second);
	/* (a full card: said, and nothing begun) */
	if (sceAppMgrGetDevInfo("ux0:", &maximum, &free_bytes) >= 0 && maximum && free_bytes < VITA_REPORT_SPACE_KEPT)
	{
		snprintf(report_line, sizeof(report_line), "The card is full: a report needs %d MB free.",
			VITA_REPORT_SPACE_KEPT >> 20);
		vita_host_log("report: not begun, the card is full");
		__atomic_store_n(&report_state, REPORT_FAILED, __ATOMIC_RELEASE);
		return 1;
	}
	__atomic_store_n(&report_state, REPORT_SAVING, __ATOMIC_RELEASE);
	if (vita_host_thread_start_stack("halo report", report_thread, NULL, -1, REPORT_PRIORITY, REPORT_STACK_SIZE) != 0)
	{
		__atomic_store_n(&report_state, REPORT_NONE, __ATOMIC_RELEASE);
		vita_host_log("report: its thread could not be started");
		return 0;
	}
	return 1;
}

int console_port_report_state(char *line, int size)
{
	int state = __atomic_load_n(&report_state, __ATOMIC_ACQUIRE);

	if (line && size > 0)
		snprintf(line, (size_t)size, "%s", state == REPORT_SAVED || state == REPORT_FAILED ? report_line : "");
	return state;
}

void console_port_report_forget(void)
{
	if (__atomic_load_n(&report_state, __ATOMIC_ACQUIRE) != REPORT_SAVING)
		__atomic_store_n(&report_state, REPORT_NONE, __ATOMIC_RELEASE);
}
