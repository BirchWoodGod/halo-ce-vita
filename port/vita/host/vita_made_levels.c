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

It reads the first bytes of those two files and nothing else, and writes
nothing. It is not part of the updater (host/vita_update.c), which never
opens these folders. Only a build with the Halo 2 and Halo 3 modes has any
such level to look at.
*/

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vita_host.h"
#include "vita_update.h"

#ifndef VITA_DATA_DIRECTORY
#define VITA_DATA_DIRECTORY "ux0:data/warthog-vita"
#endif

#ifdef HALO_HALO2

/* the tag image's head, as the game's h3_level.c writes it: "3lvl", the
version, and at 168 the module count, then each module's number, version
and key (16 bytes), in the order below */
#define IMAGE_MAGIC 0x6C766C33UL
#define IMAGE_VERSION 4
#define IMAGE_MODULES 168
#define IMAGE_HEAD 256

enum
{
	_module_bsp,
	_module_bitmaps,
	_module_light,
	_module_tags,
	NUMBER_OF_MODULES,
	/* (after them in vita_made_level_versions' answer) */
	_version_halo2_make = NUMBER_OF_MODULES,
	_version_halo2_format,
	NUMBER_OF_VERSIONS
};

/* this build's versions (game/vita_halo2.c, from the game's h3_level.h and
h2_level.h) */
void vita_made_level_versions(unsigned long *versions);

static unsigned long word_at(const unsigned char *bytes)
{
	return (unsigned long)bytes[0] | (unsigned long)bytes[1] << 8 | (unsigned long)bytes[2] << 16 |
		(unsigned long)bytes[3] << 24;
}

/* 0: this build's, or not a made level to judge; 1: its tags alone are
another version's (made here when opened); 2: a heavy module is */
static int halo3_level(const char *folder, const char *name, const unsigned long *versions)
{
	unsigned char head[IMAGE_HEAD];
	char path[512];
	FILE *file;
	int module, state = 0;

	snprintf(path, sizeof(path), "%s/%s/%s.h3level", folder, name, name);
	file = fopen(path, "rb");
	if (!file)
		return 0;
	if (fread(head, 1, sizeof(head), file) != sizeof(head) || word_at(head) != IMAGE_MAGIC)
	{
		fclose(file);
		return 0;
	}
	fclose(file);
	/* (an image from before the modules: all of it is one version's) */
	if (word_at(head + 4) != IMAGE_VERSION || word_at(head + IMAGE_MODULES) != NUMBER_OF_MODULES)
		return 2;
	for (module = 0; module < NUMBER_OF_MODULES; module++)
	{
		const unsigned char *entry = head + IMAGE_MODULES + 4 + module * 16;

		if (word_at(entry) != (unsigned long)module)
			return 2;
		if (word_at(entry + 4) != versions[module])
			state = module == _module_tags ? (state > 1 ? state : 1) : 2;
	}
	return state;
}

static int manifest_number(const char *text, const char *key, unsigned long *value)
{
	size_t length = strlen(key);
	const char *line = text;

	while (line && *line)
	{
		if (!strncmp(line, key, length) && line[length] == ' ')
		{
			*value = strtoul(line + length + 1, NULL, 10);
			return 1;
		}
		line = strchr(line, '\n');
		if (line)
			line++;
	}
	return 0;
}

static int halo2_level(const char *folder, const char *name, const unsigned long *versions)
{
	char path[512], text[2048];
	unsigned long format = 0, make = 0;
	FILE *file;
	size_t size;

	snprintf(path, sizeof(path), "%s/%s/manifest.txt", folder, name);
	file = fopen(path, "rb");
	if (!file)
		return 0;
	size = fread(text, 1, sizeof(text) - 1, file);
	text[size] = 0;
	fclose(file);
	if (!manifest_number(text, "format", &format) || !manifest_number(text, "make_version", &make))
		return 0;
	return format != versions[_version_halo2_format] || make != versions[_version_halo2_make] ? 2 : 0;
}

int vita_made_levels_check(char *listed, int listed_size, int *made_here)
{
	static const struct
	{
		const char *folder, *title;
		int (*level)(const char *folder, const char *name, const unsigned long *versions);
	} titles[] =
	{
		{ VITA_DATA_DIRECTORY "/vitamaps/halo3", "Halo 3", halo3_level },
		{ VITA_DATA_DIRECTORY "/vitamaps/halo2", "Halo 2", halo2_level },
	};
	unsigned long versions[NUMBER_OF_VERSIONS];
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
			state = titles[title].level(titles[title].folder, entry->d_name, versions);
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
