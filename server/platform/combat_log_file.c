/*
COMBAT_LOG_FILE.C

The dedicated server's combat log file (port/linux/host/combat_log_file.h):
appended a line at a time, flushed each line, turned over by the day and by
its size, the old ones removed after the days kept. Only the game's main
thread calls it.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../../port/linux/host/combat_log_file.h"

/* (the files, on Linux and Windows) */
#include "../../port/linux/host/server_host.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef _WIN32
#include <dirent.h>
#include <unistd.h>
#endif

#define COMBAT_LOG_NAME "combat.log"
#define COMBAT_LOG_PREFIX "combat-"

enum
{
	PATH_SIZE = 1024,
	/* YYYY-MM-DD and its end */
	DATE_SIZE = 11,
};

static struct
{
	char folder[PATH_SIZE];
	int keep_days;
	unsigned long maximum_bytes;
	FILE *file;
	/* the day the open file is of, and its size */
	char date[DATE_SIZE];
	unsigned long size;
	/* the day whose files are full, and the lines dropped */
	char full_date[DATE_SIZE];
	unsigned long dropped;
	/* the day the old files were last looked at */
	char swept_date[DATE_SIZE];
	long long clock;
} combat_file;

/* ---------- private code */

static long long now_seconds(void)
{
	return combat_file.clock ? combat_file.clock : (long long)time(NULL);
}

static void date_of(long long seconds, char *date)
{
	time_t when = (time_t)seconds;
	struct tm parts;

	if (gmtime_r(&when, &parts))
		strftime(date, DATE_SIZE, "%Y-%m-%d", &parts);
	else
		snprintf(date, DATE_SIZE, "0000-00-00");
}

/* a date's day number (days since 1970), -1 if it is not a date */
static long day_number(const char *date)
{
	int year, month, day;
	long years, days;
	static const int before[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };

	if (strlen(date) < 10 || date[4] != '-' || date[7] != '-' || sscanf(date, "%4d-%2d-%2d", &year, &month, &day) != 3 ||
		year < 1970 || month < 1 || month > 12 || day < 1 || day > 31)
	{
		return -1;
	}
	years = year - 1970;
	/* (the leap days before the year: 1972 the first) */
	days = years * 365 + (years + 1) / 4 - (years + 69) / 100 + (years + 369) / 400;
	days += before[month - 1] + day - 1;
	if (month > 2 && (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0)))
		days++;
	return days;
}

static void path_of(const char *name, char *path, size_t size)
{
	snprintf(path, size, "%s%s%s", combat_file.folder, combat_file.folder[0] ? "/" : "", name);
}

static int file_exists(const char *path)
{
	struct stat information;

	return stat(path, &information) == 0;
}

/* the open file turned over to the first free name of its day */
static void turn_over(void)
{
	char from[PATH_SIZE], to[PATH_SIZE], name[64];
	int part;

	if (combat_file.file)
	{
		fclose(combat_file.file);
		combat_file.file = NULL;
	}
	path_of(COMBAT_LOG_NAME, from, sizeof(from));
	if (!file_exists(from) || !combat_file.date[0])
		return;
	for (part = 0; part < COMBAT_LOG_FILE_MAXIMUM_PARTS; part++)
	{
		if (part)
			snprintf(name, sizeof(name), COMBAT_LOG_PREFIX "%s.%d.log", combat_file.date, part);
		else
			snprintf(name, sizeof(name), COMBAT_LOG_PREFIX "%s.log", combat_file.date);
		path_of(name, to, sizeof(to));
		if (!file_exists(to))
		{
			rename(from, to);
			return;
		}
	}
	/* (the day's names are all taken: its lines dropped until the next) */
	snprintf(combat_file.full_date, sizeof(combat_file.full_date), "%s", combat_file.date);
}

/* the turned-over files older than the days kept, removed (once a day) */
static void sweep(const char *today)
{
	long today_number = day_number(today);

	if (!strcmp(combat_file.swept_date, today))
		return;
	snprintf(combat_file.swept_date, sizeof(combat_file.swept_date), "%s", today);
	if (combat_file.keep_days <= 0 || today_number < 0 || !combat_file.folder[0])
		return;
	{
#ifdef _WIN32
		WIN32_FIND_DATAA found;
		char pattern[PATH_SIZE];
		HANDLE search;

		path_of(COMBAT_LOG_PREFIX "*.log", pattern, sizeof(pattern));
		search = FindFirstFileA(pattern, &found);
		if (search == INVALID_HANDLE_VALUE)
			return;
		do
		{
			const char *name = found.cFileName;
#else
		DIR *directory = opendir(combat_file.folder);
		struct dirent *entry;

		if (!directory)
			return;
		while ((entry = readdir(directory)) != NULL)
		{
			const char *name = entry->d_name;
#endif
			char date[DATE_SIZE];
			long number;

			if (strncmp(name, COMBAT_LOG_PREFIX, sizeof(COMBAT_LOG_PREFIX) - 1) ||
				strlen(name) < sizeof(COMBAT_LOG_PREFIX) - 1 + 10 + 4 ||
				strcmp(name + strlen(name) - 4, ".log"))
			{
				continue;
			}
			memcpy(date, name + sizeof(COMBAT_LOG_PREFIX) - 1, 10);
			date[10] = 0;
			number = day_number(date);
			if (number >= 0 && today_number - number > combat_file.keep_days)
			{
				char path[PATH_SIZE];

				path_of(name, path, sizeof(path));
				remove(path);
			}
#ifdef _WIN32
		} while (FindNextFileA(search, &found));
		FindClose(search);
#else
		}
		closedir(directory);
#endif
	}
}

/* the file open for today: turned over first if it is another day's or
full */
static int open_file(const char *today)
{
	char path[PATH_SIZE];
	struct stat information;

	if (combat_file.file && strcmp(combat_file.date, today))
		turn_over();
	if (combat_file.file && combat_file.maximum_bytes && combat_file.size >= combat_file.maximum_bytes)
		turn_over();
	if (combat_file.file)
		return 1;
	if (!combat_file.folder[0] || !strcmp(combat_file.full_date, today))
		return 0;
	path_of(COMBAT_LOG_NAME, path, sizeof(path));
	/* (a file left from before: of the day it was last written, turned
	over if that is another day or it is full) */
	if (stat(path, &information) == 0)
	{
		date_of((long long)information.st_mtime, combat_file.date);
		if (strcmp(combat_file.date, today) ||
			(combat_file.maximum_bytes && (unsigned long)information.st_size >= combat_file.maximum_bytes))
		{
			turn_over();
			if (!strcmp(combat_file.full_date, today))
				return 0;
		}
	}
	snprintf(combat_file.date, sizeof(combat_file.date), "%s", today);
	sweep(today);
#ifdef _WIN32
	combat_file.file = fopen(path, "ab");
#else
	{
		/* (readable by the server's user alone: the lines name players'
		addresses) */
		int descriptor = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);

		if (descriptor >= 0)
		{
			host_restrict_file(descriptor, 0600);
			combat_file.file = fdopen(descriptor, "a");
			if (!combat_file.file)
				close(descriptor);
		}
	}
#endif
	if (!combat_file.file)
		return 0;
	combat_file.size = stat(path, &information) == 0 ? (unsigned long)information.st_size : 0;
	return 1;
}

/* ---------- public code */

void combat_log_file_configure(char const *folder, int keep_days, unsigned long maximum_bytes)
{
	char today[DATE_SIZE];

	if (!folder)
		folder = "";
	if (strcmp(folder, combat_file.folder))
	{
		combat_log_file_close();
		snprintf(combat_file.folder, sizeof(combat_file.folder), "%s", folder);
		combat_file.full_date[0] = 0;
	}
	combat_file.keep_days = keep_days < 0 ? 0 : keep_days > COMBAT_LOG_FILE_MAXIMUM_DAYS ?
		COMBAT_LOG_FILE_MAXIMUM_DAYS : keep_days;
	combat_file.maximum_bytes = maximum_bytes;
	combat_file.swept_date[0] = 0;
	date_of(now_seconds(), today);
	sweep(today);
}

int combat_log_file_write(char const *line, int length)
{
	char today[DATE_SIZE];

	if (!line || length < 0)
		return 0;
	date_of(now_seconds(), today);
	if (!open_file(today))
	{
		combat_file.dropped++;
		return 0;
	}
	if (fwrite(line, 1, (size_t)length, combat_file.file) != (size_t)length || fputc('\n', combat_file.file) == EOF ||
		fflush(combat_file.file) != 0)
	{
		combat_file.dropped++;
		return 0;
	}
	combat_file.size += (unsigned long)length + 1;
	return 1;
}

void combat_log_file_close(void)
{
	if (combat_file.file)
	{
		fclose(combat_file.file);
		combat_file.file = NULL;
	}
}

unsigned long combat_log_file_dropped(void)
{
	return combat_file.dropped;
}

void combat_log_file_set_clock(long long now)
{
	combat_file.clock = now;
}
