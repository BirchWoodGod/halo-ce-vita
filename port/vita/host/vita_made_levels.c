/*
VITA_MADE_LEVELS.C

After an update: which of the card's levels compiled on a PC
(vitamaps/halo3/<level>/, vitamaps/halo2/<level>/: the game's
port/linux/game/halo2/h3_vita_maps.c) were made by other versions of the
makers than this build's. The game checks each level's keys in full when the
level is opened, and makes what does not match; this only looks ahead, so
the player can be told before then: "Send updated levels from your PC
(Setup)".

- A Halo 3 level's tag image (<level>.h3level, version 4) names each of its
  modules' maker's version in its head: the BSP, the bitmaps, the light (the
  heavy ones: minutes of making on the Vita) and the tags (which the Vita
  makes itself in seconds when the level is opened). A level whose heavy
  modules are another version's is listed; one whose tags alone are is only
  counted.
- A Halo 2 level's manifest names its format and make version; one of
  another is listed (the Vita cannot make a campaign level itself).

The two files' heads are read by the setup's setup_games.c (which the YOUR
GAMES screen uses too); nothing is written. It is not part of the updater (host/vita_update.c), which never
opens these folders. Only a build with the Halo 2 and Halo 3 modes has any
such level to look at.
*/

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "setup_games.h"
#include "vita_host.h"
#include "vita_update.h"

#ifndef VITA_DATA_DIRECTORY
#define VITA_DATA_DIRECTORY "ux0:data/warthog-vita"
#endif

#ifdef HALO_HALO2

/* this build's versions (game/vita_halo2.c, from the game's h3_level.h and
h2_level.h), in setup_games.h's order */
void vita_made_level_versions(unsigned long *versions);

int vita_made_levels_check(char *listed, int listed_size, int *made_here)
{
	static const struct
	{
		const char *folder, *title;
		int number;
	} titles[] =
	{
		{ VITA_DATA_DIRECTORY "/vitamaps/halo3", "Halo 3", SETUP_GAMES_HALO3 },
		{ VITA_DATA_DIRECTORY "/vitamaps/halo2", "Halo 2", SETUP_GAMES_HALO2 },
	};
	unsigned long versions[SETUP_GAMES_VERSIONS];
	char line[400];
	unsigned int title;
	int count = 0, length = 0;

	listed[0] = 0;
	*made_here = 0;
	vita_made_level_versions(versions);
	for (title = 0; title < sizeof(titles) / sizeof(*titles); title++)
	{
		DIR *directory = opendir(titles[title].folder);
		struct dirent *entry;

		while (directory && (entry = readdir(directory)) != NULL)
		{
			int state;

			/* (a level's folder is its name: no dot in it) */
			if (strchr(entry->d_name, '.') || strlen(entry->d_name) > 48)
				continue;
			state = setup_games_level_made(titles[title].number, titles[title].folder, entry->d_name, versions);
			if (!state)
				continue;
			snprintf(line, sizeof(line), "levels: %s's %s was made for another version of Warthog: %s", titles[title].title,
				entry->d_name, state == 2 ? "send it again from the PC" : "its tags are made here when it is opened");
			vita_host_log(line);
			if (state == 1)
			{
				++*made_here;
				continue;
			}
			count++;
			if (length < listed_size - 80)
			{
				length += snprintf(listed + length, (size_t)(listed_size - length), "%s%s (%s)", length ? ", " : "", entry->d_name,
					titles[title].title);
			}
			else if (length < listed_size - 5)
				length += snprintf(listed + length, (size_t)(listed_size - length), " ...");
		}
		if (directory)
			closedir(directory);
	}
	return count;
}

#else

int vita_made_levels_check(char *listed, int listed_size, int *made_here)
{
	(void)listed_size;
	listed[0] = 0;
	*made_here = 0;
	return 0;
}

#endif
