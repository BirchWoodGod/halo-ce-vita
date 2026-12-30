/*
COMBAT_LOG_FILE.H

The dedicated server's combat log file (server/docs/combat.md): logs/
combat.log, a JSON line each event, readable by the server's user alone.
It is turned over each day (UTC) to combat-<date>.log, and when it grows
past its size to combat-<date>.<n>.log; the turned-over files older than
the days kept are removed. Built with the host's ABI (server/platform/
combat_log_file.c): plain types only.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef COMBAT_LOG_FILE_H
#define COMBAT_LOG_FILE_H

enum
{
	/* the days kept by default, and at the most */
	COMBAT_LOG_FILE_DEFAULT_DAYS = 90,
	COMBAT_LOG_FILE_MAXIMUM_DAYS = 3650,
	/* a file's size before it is turned over, by default (megabytes), and
	the files of a day at the most (past them a day's lines are dropped,
	counted, until the next day) */
	COMBAT_LOG_FILE_DEFAULT_MEGABYTES = 32,
	COMBAT_LOG_FILE_MAXIMUM_PARTS = 64,
};

/* where the file goes (the logs folder), how many days of turned-over
files are kept (0: none removed), and how big a file gets (bytes); the old
files past those days removed now. Called again, it takes the new values
(a new folder from the next line) */
void combat_log_file_configure(char const *folder, int keep_days, unsigned long maximum_bytes);
/* a line (without its newline) added; 0 if it could not be */
int combat_log_file_write(char const *line, int length);
/* the file closed (the next line opens it again) */
void combat_log_file_close(void);
/* the lines dropped since the start (the file could not be written, or
the day's files were full) */
unsigned long combat_log_file_dropped(void);

/* (for the tests) the clock the files' dates come from: seconds since
1970, UTC; 0 for the system's */
void combat_log_file_set_clock(long long now);

#endif
