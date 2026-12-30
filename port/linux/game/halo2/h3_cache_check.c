/*
H3_CACHE_CHECK.C

A check of the player's Halo 3 maps (h3_cache.h), for anyone working on
Halo 3 mode. It is debug code, off unless asked: with HALO_H3_CACHE_CHECK=1
and Halo 3 mode on, each map in its folder is opened as a level's make opens
it - the 360 disc's translated into MCC's layout (h3_x360.h), MCC's read as
they are - and one line says what was read: its kind, its tags and how many
have data, its scenario, and how many of a few groups it holds. A map that
cannot be read says why. Nothing is written; the maps are read in place.

From Project Ark's earlier test build (BirchWoodGod's h3_cache_check.c), where
HALO_ARK_H3_CHECK asked for it.
*/

#include "cseries.h"
#include "h3_cache.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <dirent.h>
#else
#include "cseries_windows.h"
#endif

void platform_log(char const *format, ...);
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);

struct h3_cache_check
{
	char const *maps_directory;
	long maps;
	long read;
};

#define GROUP(a, b, c, d) (((unsigned long)(a) << 24) | ((unsigned long)(b) << 16) | ((unsigned long)(c) << 8) | (unsigned long)(d))

static void h3_cache_check_map(
	char const *file,
	struct h3_cache_check *check)
{
	static unsigned long const groups[] =
	{
		GROUP('s', 'c', 'n', 'r'), GROUP('s', 'b', 's', 'p'), GROUP('b', 'i', 't', 'm'), GROUP('m', 'o', 'd', 'e'),
		GROUP('b', 'i', 'p', 'd'), GROUP('v', 'e', 'h', 'i'), GROUP('w', 'e', 'a', 'p'), GROUP('s', 'n', 'd', '!'),
	};
	long counts[sizeof(groups) / sizeof(*groups)] = { 0 };
	char name[64], why[H3_CACHE_WHY_SIZE];
	char const *dot;
	struct h3_cache *cache;
	long tag_count, with_data = 0, index;
	size_t length;

	/* (the file's own name, less .map: what h3_cache_open takes) */
	length = strlen(file);
	if (length <= 4 || _stricmp(file + length - 4, ".map"))
		return;
	dot = file + length - 4;
	length = (size_t)(dot - file);
	if (length >= sizeof(name))
		return;
	memcpy(name, file, length);
	name[length] = 0;
	/* (shared.map and campaign.map hold resources only: no tags to count) */
	if (!_stricmp(name, "shared") || !_stricmp(name, "campaign"))
		return;
	check->maps++;
	why[0] = 0;
	cache = h3_cache_open(check->maps_directory, name, why, sizeof(why));
	if (!cache)
	{
		platform_log("halo3: map check: %s: not read: %s", name, why[0] ? why : "?");
		return;
	}
	tag_count = h3_cache_tag_count(cache);
	for (index = 0; index < tag_count; index++)
	{
		struct h3_cache_tag tag;
		size_t group;

		if (!h3_cache_tag_get(cache, index, &tag) || !tag.address)
			continue;
		with_data++;
		for (group = 0; group < sizeof(groups) / sizeof(*groups); group++)
		{
			if (tag.group_tag == groups[group])
				counts[group]++;
		}
	}
	platform_log("halo3: map check: %s (%s): %ld tags, %ld with data here; scenario %s; scnr %ld sbsp %ld bitm %ld "
		"mode %ld bipd %ld vehi %ld weap %ld snd! %ld", name, h3_cache_is_x360(cache) ? "Xbox 360" : "MCC", tag_count,
		with_data, h3_cache_scenario_path(cache) ? h3_cache_scenario_path(cache) : "?", counts[0], counts[1], counts[2],
		counts[3], counts[4], counts[5], counts[6], counts[7]);
	check->read++;
	h3_cache_close(cache);
}

/* with HALO_H3_CACHE_CHECK=1, the maps in maps_directory (the Halo 3 folder's
game path, d:\maps_halo3\), each opened as the game opens it; nothing without
it */
void h3_cache_check_folder(
	char const *maps_directory)
{
	struct h3_cache_check check;
	char const *setting = getenv("HALO_H3_CACHE_CHECK");

	if (!setting || !atoi(setting) || !maps_directory)
		return;
	memset(&check, 0, sizeof(check));
	check.maps_directory = maps_directory;
#ifdef _WIN32
	{
		/* (the port's FindFirstFileA takes the game's path and finds its
		folder itself, xbox_files.c; its handle closed with CloseHandle) */
		char pattern[300];
		WIN32_FIND_DATAA data;
		HANDLE find;

		snprintf(pattern, sizeof(pattern), "%s*.map", maps_directory);
		if ((find = FindFirstFileA(pattern, &data)) != INVALID_HANDLE_VALUE)
		{
			do
				h3_cache_check_map(data.cFileName, &check);
			while (FindNextFileA(find, &data));
			CloseHandle(find);
		}
	}
#else
	{
		char host[1024];
		DIR *folder;
		struct dirent *entry;

		platform_translate_path(maps_directory, host, sizeof(host));
		folder = opendir(host);
		while (folder && (entry = readdir(folder)) != NULL)
			h3_cache_check_map(entry->d_name, &check);
		if (folder)
			closedir(folder);
	}
#endif
	platform_log("halo3: map check: %ld of %ld maps read", check.read, check.maps);
}
