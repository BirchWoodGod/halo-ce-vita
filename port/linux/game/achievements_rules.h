/*
ACHIEVEMENTS_RULES.H

Achievements earned in the game and sent to Delta's achievements service
(service 14), which makes them badges on the profile (delta_achievements.h).
A Delta extra, opt-in (achievements.send): who may earn them, and the queue
of the ones earned and not yet taken, kept in the save root's private
folder so that nothing earned offline is lost and each is sent once.

Halo 2: MCC's Halo 2 had achievements and the Xbox game none, so only a
game on MCC's files earns them; a game on the Xbox's keeps the original's
none. The ids are ours (one row a badge, in the services' list), never
MCC's.

The report's body, as proposed to the services (not yet a route there):

	POST /v2/achievements/reports
	{"title":"halo2","file_set":"mcc","earned":[{"id":<n>,"at":<unix>},...]}

Header only, no game dependency (tools/tests/achievements_rules_test.c).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef ACHIEVEMENTS_RULES_H
#define ACHIEVEMENTS_RULES_H

#include <stdio.h>
#include <string.h>

enum
{
	ACHIEVEMENTS_TITLE_HALO2 = 2,
	/* the most earned and not yet taken */
	ACHIEVEMENTS_QUEUE_MOST = 256,
	/* the most in one report */
	ACHIEVEMENTS_REPORT_MOST = 32,
	ACHIEVEMENTS_ID_MOST = 9999,
};

enum
{
	ACHIEVEMENTS_FILES_XBOX = 1,
	ACHIEVEMENTS_FILES_MCC,
};

/* what the game is when one is earned */
struct achievements_game
{
	int title;
	int file_set;
	/* achievements.send */
	int sending;
	/* a Delta profile signed in */
	int signed_in;
	/* a test's game, a bot's player, or a game with cheats on */
	int not_counted;
};

struct achievements_earned
{
	int title;
	int id;
	long long at;
};

struct achievements_queue
{
	int count;
	struct achievements_earned earned[ACHIEVEMENTS_QUEUE_MOST];
};

/* whether the game may earn achievements at all */
static int achievements_may_earn(struct achievements_game const *game)
{
	if (!game->sending || !game->signed_in || game->not_counted)
		return 0;
	/* (Halo 2: MCC's files only; the Xbox game had none) */
	if (game->title == ACHIEVEMENTS_TITLE_HALO2)
		return game->file_set == ACHIEVEMENTS_FILES_MCC;
	return 0;
}

/* one earned, kept until the services take it: 1, or 0 when it's already
waiting, isn't an id, or the queue is full (the oldest are never dropped:
the newest waits for room) */
static int achievements_queue_add(struct achievements_queue *queue, int title, int id, long long at)
{
	int index;

	if (id < 1 || id > ACHIEVEMENTS_ID_MOST || queue->count >= ACHIEVEMENTS_QUEUE_MOST)
		return 0;
	for (index = 0; index < queue->count; index++)
	{
		if (queue->earned[index].title == title && queue->earned[index].id == id)
			return 0;
	}
	queue->earned[queue->count].title = title;
	queue->earned[queue->count].id = id;
	queue->earned[queue->count].at = at;
	queue->count++;
	return 1;
}

/* the report of a title's waiting achievements (the oldest first, at most
ACHIEVEMENTS_REPORT_MOST) into out: its length, 0 when none wait or it
doesn't fit */
static int achievements_report(struct achievements_queue const *queue, int title, char const *file_set,
	char *out, int size)
{
	int index, length, reported = 0;

	if (title != ACHIEVEMENTS_TITLE_HALO2)
		return 0;
	length = snprintf(out, (size_t)size, "{\"title\":\"halo2\",\"file_set\":\"%s\",\"earned\":[", file_set);
	for (index = 0; index < queue->count && reported < ACHIEVEMENTS_REPORT_MOST; index++)
	{
		if (queue->earned[index].title != title)
			continue;
		if (length < 0 || length >= size)
			return 0;
		length += snprintf(out + length, (size_t)(size - length), "%s{\"id\":%d,\"at\":%lld}", reported ? "," : "",
			queue->earned[index].id, queue->earned[index].at);
		reported++;
	}
	if (!reported || length < 0 || length >= size)
		return 0;
	length += snprintf(out + length, (size_t)(size - length), "]}");
	return length < size ? length : 0;
}

/* the services took a title's report: its first count (as achievements_report
listed them) leave the queue */
static void achievements_queue_taken(struct achievements_queue *queue, int title, int count)
{
	int index, kept = 0;

	for (index = 0; index < queue->count; index++)
	{
		if (queue->earned[index].title == title && count > 0)
		{
			count--;
			continue;
		}
		queue->earned[kept++] = queue->earned[index];
	}
	queue->count = kept;
}

/* the queue as the file keeps it, a line each: "<title> <id> <at>" */
static int achievements_queue_write(struct achievements_queue const *queue, char *out, int size)
{
	int index, length = 0;

	if (size < 1)
		return 0;
	out[0] = 0;
	for (index = 0; index < queue->count; index++)
	{
		int written = snprintf(out + length, (size_t)(size - length), "%d %d %lld\n", queue->earned[index].title,
			queue->earned[index].id, queue->earned[index].at);

		if (written < 0 || written >= size - length)
			return 0;
		length += written;
	}
	return length;
}

/* the queue read back from its file (a line that isn't one is passed over) */
static void achievements_queue_read(struct achievements_queue *queue, char const *text)
{
	char const *line = text;

	queue->count = 0;
	while (line && *line)
	{
		int title, id;
		long long at;
		char const *next = strchr(line, '\n');

		if (sscanf(line, "%d %d %lld", &title, &id, &at) == 3)
			achievements_queue_add(queue, title, id, at);
		line = next ? next + 1 : NULL;
	}
}

#endif
