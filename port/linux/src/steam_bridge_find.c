/*
STEAM_BRIDGE_FIND.C

Where the bridge's client backend finds a steam_api library
(steam_client_bridge.h), always one already on the player's computer:

- paths.steam_api, when set.
- Windows (64-bit): the steam_api64.dll inside MCC's install, in any of
  the player's Steam libraries (steam_workshop.c). Only the folders a game
  keeps its programs in are looked through (Engine/.../Win64,
  MCC/Binaries/Win64), not MCC's maps.
- macOS, Linux and the BSDs: MCC's library is a Windows one, and Steam
  itself ships none (only its client library, whose interfaces are not
  documented), so the steam_api library some other installed game ships,
  found in steamapps/common within a bounded walk (on Linux the newest SDK's
  first: rank_libraries). One built for another
  architecture (an x86_64-only one under arm64) won't load, and the next
  is tried (steam_bridge_api.c).

SPDX-FileCopyrightText: Milenko x Horrible Dev
SPDX-License-Identifier: MIT
*/
#if !defined(HALO_MCC) || HALO_MCC /* Halo MCC maps (halo_port_features.h): a console builds this to nothing */

#include "steam_client_bridge.h"
#include "steam_workshop.h"
#include "posix.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *config_string(const char *name);

#if defined(_WIN32)
#define LIBRARY_NAME "steam_api64.dll"
#elif defined(__APPLE__)
#define LIBRARY_NAME "libsteam_api.dylib"
#else
#define LIBRARY_NAME "libsteam_api.so"
#endif

enum
{
	/* the folders a walk looks into at most */
	WALK_BUDGET = 6000,
};

static int is_file(const char *path)
{
	struct posix_file_information information;

	return posix_stat(path, &information) == 0 && !(information.flags & _posix_file_is_directory);
}

static int is_directory(const char *path)
{
	struct posix_file_information information;

	return posix_stat(path, &information) == 0 && (information.flags & _posix_file_is_directory);
}

static int same_name(const char *a, const char *b, int prefix)
{
	for (; *a && *b; a++, b++)
	{
		char x = *a >= 'A' && *a <= 'Z' ? (char)(*a + 32) : *a;
		char y = *b >= 'A' && *b <= 'Z' ? (char)(*b + 32) : *b;

		if (x != y)
			return 0;
	}
	return !*b && (prefix || !*a);
}

/* (Windows: the folders on the way to a game's programs) */
static int program_folder(const char *name)
{
#ifdef _WIN32
	static const char *const names[] = { "engine", "mcc", "binaries", "thirdparty", "steamworks", "win64" };
	int index;

	for (index = 0; index < (int)(sizeof(names) / sizeof(names[0])); index++)
	{
		if (same_name(name, names[index], 0))
			return 1;
	}
	/* (Unreal's Steamworks/Steamv1NN) */
	return same_name(name, "steamv", 1);
#else
	/* (anywhere but a game's data: links and dot folders passed over) */
	return name[0] != '.' && !same_name(name, "__macosx", 0);
#endif
}

struct walk
{
	char (*paths)[STEAM_BRIDGE_PATH_SIZE];
	int maximum;
	int count;
	int budget;
};

static void walk(struct walk *state, const char *folder, int depth)
{
	char found[256], child[STEAM_BRIDGE_PATH_SIZE], name[256];
	void *directory;

	if (state->count >= state->maximum || state->budget-- <= 0)
		return;
	if (posix_find_entry_case_insensitive(folder, LIBRARY_NAME, found, sizeof(found)) &&
		snprintf(child, sizeof(child), "%s/%s", folder, found) < (int)sizeof(child) && is_file(child))
	{
		snprintf(state->paths[state->count++], STEAM_BRIDGE_PATH_SIZE, "%s", child);
		return;
	}
	if (depth <= 0 || !(directory = posix_directory_open(folder)))
		return;
	while (state->count < state->maximum && state->budget > 0 && posix_directory_next(directory, name, sizeof(name)))
	{
		if (program_folder(name) && snprintf(child, sizeof(child), "%s/%s", folder, name) < (int)sizeof(child) &&
			!posix_is_link(child) && is_directory(child))
		{
			walk(state, child, depth - 1);
		}
	}
	posix_directory_close(directory);
}

#ifdef __linux__
enum
{
	/* the libraries a Linux walk gathers before it picks (rank_libraries) */
	LINUX_CANDIDATES = 32,
};

void platform_log(const char *format, ...);

/* whether a library's file names SteamAPI_InitFlat (SDK 1.58 and later):
its export's name, as its dynamic string table holds it, ended by a zero.
Read, not loaded: loading runs the library's own code */
static int exports_init_flat(const char *path)
{
	static const char name[] = "SteamAPI_InitFlat";
	enum { NAME = sizeof(name), CHUNK = 65536, MOST = 64 << 20 };
	unsigned char *buffer = malloc(CHUNK + NAME);
	FILE *file = buffer ? fopen(path, "rb") : NULL;
	size_t kept = 0, got, read_in = 0, index;
	int found = 0;

	while (file && !found && read_in < MOST && (got = fread(buffer + kept, 1, CHUNK, file)) > 0)
	{
		size_t have = kept + got;

		read_in += got;
		for (index = 0; index + NAME <= have && !found; index++)
		{
			if (buffer[index] == 'S' && !memcmp(buffer + index, name, NAME))
				found = 1;
		}
		/* (a name across two reads: the last bytes kept for the next) */
		kept = have < NAME - 1 ? have : NAME - 1;
		memmove(buffer, buffer + have - kept, kept);
	}
	if (file)
		fclose(file);
	free(buffer);
	return found;
}

/* the game folder a library is in (the name after steamapps/common), for
the log: never the player's own folders */
static const char *library_game(const char *path, char *game, size_t size)
{
	const char *common = strstr(path, "/steamapps/common/");
	size_t length;

	if (!common)
		return "another folder";
	common += strlen("/steamapps/common/");
	length = strcspn(common, "/");
	snprintf(game, size, "%.*s", (int)length, common);
	return game;
}

/* game issue #2468: any game's library may be the one found first, and an
old one crashed in the Workshop's first item query. The libraries found are
ranked: one exporting SteamAPI_InitFlat (the newest SDKs) first, then the
newest file; the rest stay after them, each tried in turn if the one before
won't load (steam_bridge_api.c) */
static int rank_libraries(char (*found)[STEAM_BRIDGE_PATH_SIZE], int count,
	char (*paths)[STEAM_BRIDGE_PATH_SIZE], int maximum)
{
	int flat[LINUX_CANDIDATES], used[LINUX_CANDIDATES], index, out, best;
	posix_ulong time[LINUX_CANDIDATES];
	char game[128];

	for (index = 0; index < count; index++)
	{
		struct posix_file_information information;

		flat[index] = exports_init_flat(found[index]);
		time[index] = posix_stat(found[index], &information) == 0 ? information.modification_seconds : 0;
		used[index] = 0;
	}
	for (out = 0; out < maximum && out < count; out++)
	{
		best = -1;
		for (index = 0; index < count; index++)
		{
			if (!used[index] && (best < 0 || flat[index] > flat[best] ||
				(flat[index] == flat[best] && time[index] > time[best])))
			{
				best = index;
			}
		}
		used[best] = 1;
		snprintf(paths[out], STEAM_BRIDGE_PATH_SIZE, "%s", found[best]);
		if (!out)
			platform_log("Workshop: the steam_api library first tried is %s's, of %d found (%s)",
				library_game(found[best], game, sizeof(game)), count,
				flat[best] ? "the newest SDK's: it has SteamAPI_InitFlat" :
				"none has SteamAPI_InitFlat: the newest file");
	}
	return out;
}
#endif

#if !defined(_WIN32) || defined(_WIN64)
/* the Steam libraries walked: MCC's install on Windows, the games elsewhere */
static int walk_libraries(char (*paths)[STEAM_BRIDGE_PATH_SIZE], int maximum)
{
	char (*libraries)[STEAM_WORKSHOP_PATH_SIZE] = malloc(sizeof(*libraries) * STEAM_WORKSHOP_MAXIMUM_LIBRARIES);
	int count = libraries ? steam_workshop_libraries(libraries, STEAM_WORKSHOP_MAXIMUM_LIBRARIES) : 0, index;
	struct walk state;
#ifdef __linux__
	/* (Linux: more gathered than asked for, then ranked: rank_libraries) */
	char (*found)[STEAM_BRIDGE_PATH_SIZE] = malloc(sizeof(*found) * LINUX_CANDIDATES);

	if (!found)
	{
		free(libraries);
		return 0;
	}
	state.paths = found;
	state.maximum = LINUX_CANDIDATES;
#else
	state.paths = paths;
	state.maximum = maximum;
#endif
	state.count = 0;
	state.budget = WALK_BUDGET;
	for (index = 0; index < count && state.count < state.maximum; index++)
	{
		char folder[STEAM_WORKSHOP_PATH_SIZE + 64];

#ifdef _WIN32
		snprintf(folder, sizeof(folder), "%s/steamapps/common/Halo The Master Chief Collection", libraries[index]);
		walk(&state, folder, 6);
#else
		snprintf(folder, sizeof(folder), "%s/steamapps/common", libraries[index]);
		walk(&state, folder, 9);
#endif
	}
	free(libraries);
#ifdef __linux__
	count = rank_libraries(found, state.count, paths, maximum);
	free(found);
	return count;
#else
	return state.count;
#endif
}
#endif

int steam_bridge_api_library_paths(char (*paths)[STEAM_BRIDGE_PATH_SIZE], int maximum, int search)
{
	const char *setting = config_string("paths.steam_api");

	if (maximum <= 0)
		return 0;
	if (setting && setting[0])
		return snprintf(paths[0], STEAM_BRIDGE_PATH_SIZE, "%s", setting) < STEAM_BRIDGE_PATH_SIZE && is_file(paths[0]);
#if defined(_WIN32) && !defined(_WIN64)
	/* (MCC's library is 64-bit: a 32-bit game can't load it) */
	(void)search;
	return 0;
#elif defined(_WIN32)
	/* (Windows: MCC's own, a short walk, even from the game's thread) */
	(void)search;
	return walk_libraries(paths, maximum);
#else
	return search ? walk_libraries(paths, maximum) : 0;
#endif
}

int steam_bridge_steam_present(void)
{
	char (*libraries)[STEAM_WORKSHOP_PATH_SIZE] = malloc(sizeof(*libraries) * STEAM_WORKSHOP_MAXIMUM_LIBRARIES);
	int count = libraries ? steam_workshop_libraries(libraries, STEAM_WORKSHOP_MAXIMUM_LIBRARIES) : 0;

	free(libraries);
	return count > 0;
}
#endif /* HALO_MCC */
