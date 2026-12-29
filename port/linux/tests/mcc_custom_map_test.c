/*
MCC_CUSTOM_MAP_TEST.C

Tests of port/linux/game/halo2/mcc_custom_map.c (tools/test_mcc_custom_map.py):
the test makes a scratch folder with a Workshop item's layout and runs this
with its path.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../game/halo2/mcc_custom_map.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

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

static void path_of(char *out, size_t size, char const *root, char const *relative)
{
	snprintf(out, size, "%s/%s", root, relative);
}

int main(int argc, char **argv)
{
	char const *root = argc > 1 ? argv[1] : ".";
	char path[1024], stem[MCC_CUSTOM_MAP_STEM_SIZE];
	struct mcc_custom_map map;

	/* the stock lists */
	CHECK(mcc_custom_map_stock(3, "snowbound"), "Snowbound is Halo 3's");
	CHECK(mcc_custom_map_stock(3, "Snowbound"), "any case");
	CHECK(mcc_custom_map_stock(2, "coagulation"), "Coagulation is Halo 2's");
	CHECK(!mcc_custom_map_stock(2, "snowbound"), "Snowbound isn't Halo 2's");
	CHECK(!mcc_custom_map_stock(3, "coldsnap"), "Coldsnap isn't stock");
	CHECK(!mcc_custom_map_stock(1, "snowbound"), "no other title");

	/* ScenarioFile's two shapes */
	CHECK(mcc_custom_map_scenario_stem("coldsnap", stem) && !strcmp(stem, "coldsnap"), "a stem");
	CHECK(mcc_custom_map_scenario_stem("levels/mod_levels/koi_r9_walk/koi_swamp", stem) &&
		!strcmp(stem, "koi_swamp"), "a path with /");
	CHECK(mcc_custom_map_scenario_stem("scenarios\\multi\\Chronopolis\\Chronopolis", stem) &&
		!strcmp(stem, "chronopolis"), "a path with \\, in lower case");
	CHECK(mcc_custom_map_scenario_stem("megacoag.map", stem) && !strcmp(stem, "megacoag"), "with .map");
	CHECK(!mcc_custom_map_scenario_stem("levels/multi/", stem), "no name");
	CHECK(!mcc_custom_map_scenario_stem("..", stem), "dots");

	/* Coldsnap: header snowbound, its package's id, version and texts */
	path_of(path, sizeof(path), root, "set/coldsnap.map");
	CHECK(mcc_custom_map_read(3, path, "en", &map), "Coldsnap read");
	CHECK(map.custom, "Coldsnap is custom");
	CHECK(!strcmp(map.stem, "coldsnap"), "its stem");
	CHECK(map.workshop_id == 3837531017ULL, "its Workshop id");
	CHECK(map.version[0] == 1 && map.version[1] == 0 && map.version[2] == 1, "its ModVersion");
	CHECK(!strcmp(map.name, "Coldsnap"), "its name from the map's JSON");
	CHECK(!strcmp(map.description, "A frozen plateau."), "its description");
	CHECK(!strcmp(map.map_json, "multiplayer/coldsnap.json"), "its JSON");
	CHECK(!strcmp(map.large, "images/large.png") && !strcmp(map.thumbnail, "images/thumbnail.png") &&
		!strcmp(map.loading, "images/loading.png"), "its pictures, / separators");
	CHECK(mcc_custom_map_read(3, path, "es", &map) && !strcmp(map.name, "Coldsnap (es)"), "the player's language");
	CHECK(mcc_custom_map_read(3, path, "es-MX", &map) && !strcmp(map.name, "Coldsnap (es)"),
		"a region falls back to its language");
	CHECK(mcc_custom_map_read(3, path, "ja", &map) && !strcmp(map.name, "Coldsnap"), "else Neutral");
	CHECK(mcc_custom_map_read(2, path, "en", &map) && !map.package[0], "a Halo 3 item isn't Halo 2's package");

	/* a ScenarioFile with a path, the item's title for a map with none, an id from the folder */
	path_of(path, sizeof(path), root, "set/koi_swamp.map");
	CHECK(mcc_custom_map_read(3, path, NULL, &map) && map.custom && map.workshop_id == 3853849156ULL &&
		!strcmp(map.map_json, "multiplayer/koi_swamp.json") && !strcmp(map.name, "Koi Swamp Item"),
		"Koi Swamp: its JSON by a path, the item's name, the folder's id");

	/* a stock stem in a package is still custom */
	path_of(path, sizeof(path), root, "set/snowbound.map");
	CHECK(mcc_custom_map_read(3, path, NULL, &map) && map.custom && map.workshop_id == 1234, "a packaged snowbound.map");

	/* stock: a stock stem with no package */
	path_of(path, sizeof(path), root, "stock/snowbound.map");
	CHECK(mcc_custom_map_read(3, path, NULL, &map) && !map.custom && !map.package[0] && !map.workshop_id,
		"stock Snowbound");
	/* a loose map that isn't stock */
	path_of(path, sizeof(path), root, "stock/loose.map");
	CHECK(mcc_custom_map_read(3, path, NULL, &map) && map.custom && !map.package[0], "a loose custom map");

	/* a JSON path leaving the package is passed over */
	path_of(path, sizeof(path), root, "set/escape.map");
	CHECK(mcc_custom_map_read(3, path, NULL, &map) && map.custom && !map.map_json[0], "no JSON outside the item");

	/* links followed one at a time: the first package on the way, its map's JSON by the item's file name */
	path_of(path, sizeof(path), root, "set/linked.map");
	CHECK(mcc_custom_map_read(3, path, NULL, &map) && map.custom && map.workshop_id == 999000001ULL &&
		!strcmp(map.stem, "linked") && !strcmp(map.map_json, "multiplayer/wstest.json"), "a link to an item's link");

	/* kept, and read again once the file changes */
	path_of(path, sizeof(path), root, "set/coldsnap.map");
	CHECK(mcc_custom_map_find(3, path, "en", &map) && map.workshop_id == 3837531017ULL, "kept once");
	CHECK(mcc_custom_map_find(3, path, "en", &map) && map.workshop_id == 3837531017ULL, "kept twice");

	/* the digests (their values checked by tools/test_mcc_custom_map.py) */
	{
		unsigned char metadata[32], digest[32], again[32];
		char const *names[3] = { "set/coldsnap.map", "stock/loose.map", "set/linked.map" };
		int k, n;

		for (n = 0; n < 3; n++)
		{
			path_of(path, sizeof(path), root, names[n]);
			CHECK(mcc_custom_map_read(3, path, NULL, &map), "read for its digest");
			mcc_custom_map_metadata_digest(&map, metadata);
			CHECK(mcc_custom_map_digest(path, &map, digest), "a whole digest");
			CHECK(mcc_custom_map_digest(path, &map, again) && !memcmp(digest, again, 32), "kept the same");
			printf("digest %s ", names[n]);
			for (k = 0; k < 32; k++)
				printf("%02x", metadata[k]);
			printf(" ");
			for (k = 0; k < 32; k++)
				printf("%02x", digest[k]);
			printf("\n");
		}
		path_of(path, sizeof(path), root, "missing.map");
		CHECK(!mcc_custom_map_digest(path, &map, digest), "no file: no digest");
	}

	printf("%s\n", failures ? "FAILED" : "ok");
	return failures ? 1 : 0;
}
