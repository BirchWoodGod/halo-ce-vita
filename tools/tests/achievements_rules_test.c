/*
ACHIEVEMENTS_RULES_TEST.C

Achievements earned and sent (port/linux/game/achievements_rules.h), for
tools/test_achievements_rules.py.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include <stdlib.h>

#include "achievements_rules.h"

int main(int argc, char **argv)
{
	static struct achievements_queue queue;
	char text[8192];
	int index;

	/* "may <title> <files> <sending> <signed in> <not counted>" */
	if (argc >= 7 && !strcmp(argv[1], "may"))
	{
		struct achievements_game game;

		game.title = atoi(argv[2]);
		game.file_set = atoi(argv[3]);
		game.sending = atoi(argv[4]);
		game.signed_in = atoi(argv[5]);
		game.not_counted = atoi(argv[6]);
		printf("%d\n", achievements_may_earn(&game));
		return 0;
	}
	/* "queue <id>..." : each added at 1000 + its place, then the report,
	the report after the first is taken, and the file read back */
	if (argc >= 2 && !strcmp(argv[1], "queue"))
	{
		struct achievements_queue read;

		for (index = 2; index < argc; index++)
			printf("add %d\n", achievements_queue_add(&queue, 2, atoi(argv[index]), 1000 + index));
		printf("report %s\n", achievements_report(&queue, 2, "mcc", text, sizeof(text)) ? text : "none");
		achievements_queue_write(&queue, text, sizeof(text));
		achievements_queue_read(&read, text);
		printf("read %d of %d\n", read.count, queue.count);
		achievements_queue_taken(&queue, 2, ACHIEVEMENTS_REPORT_MOST);
		printf("left %d\n", queue.count);
		printf("report %s\n", achievements_report(&queue, 2, "mcc", text, sizeof(text)) ? text : "none");
		return 0;
	}
	if (argc >= 2 && !strcmp(argv[1], "full"))
	{
		for (index = 1; index <= ACHIEVEMENTS_QUEUE_MOST + 5; index++)
			achievements_queue_add(&queue, 2, index, index);
		printf("%d %d\n", queue.count, queue.earned[0].id);
		return 0;
	}
	if (argc >= 3 && !strcmp(argv[1], "read"))
	{
		achievements_queue_read(&queue, argv[2]);
		printf("%d\n", queue.count);
		return 0;
	}
	return 9;
}
