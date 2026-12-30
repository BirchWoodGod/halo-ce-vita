/*
The game files' JSON readers (port/linux/src/game_files_readers.h), each
on its kind's documents: tools/test_game_files_readers.py runs it.

	game_files_readers_test network <file> <playlist>
		every test setting's value, a line each ("name value"), then
		"read 1" or "read 0"
	game_files_readers_test playlist <file> <id>
		"read N", the name and the description
	game_files_readers_test game_set <file> <id>
		"read N", then "map variant weight" for each entry
	game_files_readers_test ban_text <file> <reason>
		"read N" and the text

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "game_files_readers.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct game_files_setting settings[] =
{
	{ "events_positions", 2, 0, 60 },
	{ "base_search_time", 240000, 0, 3600000 },
	{ "latency_offset", -50, -1000, 1000 },
};

static char *file_read(const char *path, size_t *size)
{
	FILE *file = fopen(path, "rb");
	char *data;
	long length;

	if (!file)
		return NULL;
	fseek(file, 0, SEEK_END);
	length = ftell(file);
	fseek(file, 0, SEEK_SET);
	data = malloc((size_t)length + 1);
	if (!data || fread(data, 1, (size_t)length, file) != (size_t)length)
	{
		fclose(file);
		free(data);
		return NULL;
	}
	fclose(file);
	data[length] = 0;
	*size = (size_t)length;
	return data;
}

int main(int count, char **arguments)
{
	size_t size = 0;
	char *data;

	if (count != 4 || !(data = file_read(arguments[2], &size)))
		return 2;
	if (!strcmp(arguments[1], "network"))
	{
		long long values[3];
		int index, read = game_files_network(data, size, settings, 3, arguments[3][0] ? arguments[3] : NULL, values);

		for (index = 0; index < 3; index++)
			printf("%s %lld\n", settings[index].name, values[index]);
		printf("read %d\n", read);
	}
	else if (!strcmp(arguments[1], "playlist"))
	{
		char name[GAME_FILES_READERS_NAME_SIZE], description[GAME_FILES_READERS_DESCRIPTION_SIZE];
		int read = game_files_playlist(data, size, arguments[3], name, sizeof(name), description, sizeof(description));

		printf("read %d\n%s\n%s\n", read, name, description);
	}
	else if (!strcmp(arguments[1], "game_set"))
	{
		struct game_files_game_set set;
		int index, read = game_files_game_set(data, size, arguments[3], &set);

		printf("read %d\n", read);
		for (index = 0; index < set.count; index++)
			printf("%s %s %d\n", set.entries[index].map, set.entries[index].variant, set.entries[index].weight);
	}
	else if (!strcmp(arguments[1], "ban_text"))
	{
		char text[GAME_FILES_READERS_BAN_TEXT_SIZE];
		int read = game_files_ban_text(data, size, atoll(arguments[3]), text, sizeof(text));

		printf("read %d\n%s\n", read, text);
	}
	else
		return 2;
	free(data);
	return 0;
}
