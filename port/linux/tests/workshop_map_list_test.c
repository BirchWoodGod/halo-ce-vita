/*
WORKSHOP_MAP_LIST_TEST.C

Runs port/linux/game/halo2/workshop_map_list.c over scratch Steam libraries
(tools/test_workshop_map_list.py) and prints each row, one a line:
level|campaign|refused|name|description|why|pictures that are there|item id.
The item 2000 is opted out; the level broken@3000 is refused by the hooks.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../game/halo2/workshop_map_list.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (posix_files.c's, on opendir) */
void *posix_directory_open(const char *path)
{
	return opendir(path);
}

int posix_directory_next(void *directory, char *name, unsigned long name_size)
{
	struct dirent *entry;

	while ((entry = readdir((DIR *)directory)) != NULL)
	{
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		snprintf(name, name_size, "%s", entry->d_name);
		return 1;
	}
	return 0;
}

void posix_directory_close(void *directory)
{
	closedir((DIR *)directory);
}

static int opted_out(char const *item_id, void *context)
{
	(*(int *)context)++;
	return !strcmp(item_id, "2000");
}

static int refused(int title, char const *level, char *why, unsigned long why_size, void *context)
{
	(void)context;
	if (strcmp(level, "broken@3000"))
		return 0;
	snprintf(why, why_size, "It was made for a different shared.map (Halo %d).", title);
	return 1;
}

int main(int argc, char **argv)
{
	static struct workshop_map_entry entries[WORKSHOP_MAP_LIST_MOST];
	char const *folders[4];
	struct workshop_map_list_hooks hooks;
	int asked = 0, title, count, k, skipped, most;

	if (argc < 5)
	{
		fprintf(stderr, "usage: %s title most language folder...\n", argv[0]);
		return 2;
	}
	title = atoi(argv[1]);
	most = atoi(argv[2]);
	for (k = 0; k + 4 < argc && k < 4; k++)
		folders[k] = argv[k + 4];
	memset(&hooks, 0, sizeof(hooks));
	hooks.opted_out = opted_out;
	hooks.refused = refused;
	hooks.language = argv[3][0] ? argv[3] : NULL;
	hooks.context = &asked;
	count = workshop_map_list_build(title, folders, k, &hooks, entries, most, &skipped);
	printf("count %d opted_out %d\n", count, skipped);
	for (k = 0; k < count; k++)
	{
		struct workshop_map_entry const *e = &entries[k];
		int p;

		printf("%s|%d|%d|%s|%s|%s|", e->level, e->campaign, e->refused, e->name, e->description, e->why);
		for (p = 0; p < WORKSHOP_MAP_LIST_PICTURES; p++)
		{
			char const *name = strrchr(e->pictures[p], '/');

			printf("%s%s", p ? "," : "", e->pictures[p][0] ? (name ? name + 1 : e->pictures[p]) : "");
		}
		printf("|%s\n", e->item_id);
	}
	/* (a picture's bytes, read and let go) */
	for (k = 0; k < count; k++)
	{
		if (entries[k].pictures[0][0])
		{
			long size = 0;
			unsigned char *data = workshop_map_list_read_file(entries[k].pictures[0], &size);

			printf("read %s %ld\n", entries[k].level, size);
			workshop_map_list_free_file(data);
			break;
		}
	}
	return 0;
}
