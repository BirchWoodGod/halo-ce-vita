/*
WORKSHOP_GAMES_TEST.C

Tests of which game an MCC Workshop item is for, from its ModInfo.json's
Engine (steam_workshop_read_item, workshop_games.h), and of the map
blacklist's Workshop ids (map_index_workshop_blacklisted: an author's
opt-out). Synthetic ModInfo.json, in the shape MCC's tools write. Built and
run by tools/test_workshop_list.py; exits nonzero on a failure.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/steam_workshop.h"
#include "../src/workshop_games.h"
#include "../src/map_index.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (the folder scanning steam_workshop.c also holds: not called here) */
#define NEVER(name) void name(void) { abort(); }
NEVER(posix_directory_close) NEVER(posix_directory_next) NEVER(posix_directory_open)
NEVER(posix_file_information) NEVER(posix_file_is_directory) NEVER(posix_find_entry_case_insensitive)
NEVER(posix_stat) NEVER(platform_data_root) NEVER(config_boolean) NEVER(config_string)
NEVER(mcc_manifest_load) NEVER(workshop_browser_opted_out)

static int failures;

#define CHECK(condition) \
	do \
	{ \
		if (!(condition)) \
		{ \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

/* a ModInfo.json of MCC's tools' shape, for engine, with one multiplayer map */
static int modinfo_game(const char *engine)
{
	static struct steam_workshop_item_text item;
	char text[1024];

	snprintf(text, sizeof(text),
		"{\n\t\"ModIdentifier\": {\"ModGuid\": \"07472e0a-4f7f-4fab-a192-d139ca148dfa\",\n"
		"\t\t\"HostedModIds\": {\"SteamWorkshopId\": 3115799164}},\n"
		"\t\"ModVersion\": {\"Major\": 1, \"Minor\": 0, \"Patch\": 0},\n"
		"\t\"MinAppVersion\": {\"Major\": 1, \"Minor\": 3385, \"Patch\": 0},\n"
		"\t\"MaxAppVersion\": {\"Major\": 0, \"Minor\": 0, \"Patch\": 0},\n"
		"\t%s%s%s\n"
		"\t\"Title\": {\"Neutral\": \"Synthetic\"},\n"
		"\t\"InheritSharedFiles\": \"FromMCC\",\n"
		"\t\"GameModContents\": {\"HasSharedFiles\": false, \"HasCampaign\": false,\n"
		"\t\t\"MultiplayerMaps\": [\"multiplayer/megacoag.json\"]}\n}",
		engine ? "\"Engine\": \"" : "", engine ? engine : "", engine ? "\"," : "");
	if (!steam_workshop_read_item(text, (int)strlen(text), &item))
		return -1;
	CHECK(item.map_count == 1 && !strcmp(item.title, "Synthetic"));
	CHECK(item.halo1 == (item.game == WORKSHOP_GAME_HALO1));
	return item.game;
}

/* a map index with the given blacklist entries (read_index reads it; the
signature is map_index_check's, not looked at here) */
static int blocked(const char *entries, const char *id)
{
	static char document[2048];
	struct map_index_block block;

	snprintf(document, sizeof(document),
		"{\"map_index\":1,\"serial\":7,\"issued\":1700000000,\"expires\":1900000000,\"refresh\":3600,"
		"\"halt\":false,\"maps\":[],\"blacklist\":[%s]}", entries);
	memset(&block, 0, sizeof(block));
	if (!map_index_workshop_blacklisted(document, strlen(document), id, &block))
		return 0;
	CHECK(block.kind == MAP_INDEX_BLOCK_WORKSHOP);
	return 1;
}

int main(void)
{
	/* the Engine names the game: the three, exactly; any other game none */
	CHECK(modinfo_game("Halo1") == WORKSHOP_GAME_HALO1);
	CHECK(modinfo_game("Halo2") == WORKSHOP_GAME_HALO2);
	CHECK(modinfo_game("Halo3") == WORKSHOP_GAME_HALO3);
	CHECK(modinfo_game("Halo2A") == 0);
	CHECK(modinfo_game("Halo2AMP") == 0);
	CHECK(modinfo_game("Halo3ODST") == 0);
	CHECK(modinfo_game("HaloReach") == 0);
	CHECK(modinfo_game("Halo4") == 0);
	CHECK(modinfo_game("halo2") == 0);
	CHECK(modinfo_game("Halo2 ") == 0);
	CHECK(modinfo_game("") == 0);
	/* (no Engine at all: a sound item, of no game) */
	CHECK(modinfo_game(NULL) == 0);
	CHECK(workshop_game_of_engine(NULL) == 0);

	/* the author opt-out: a "workshop" blacklist entry, the id's digits with
	zeros before them to 64 */
	{
		static const char entry[] =
			"{\"hash\":\"0000000000000000000000000000000000000000000000000000003115799164\",\"kind\":\"workshop\","
			"\"name\":\"Hemostasis\",\"reason\":\"its author asked that it stay in MCC\",\"since\":1735000000}";
		static const char sha[] =
			"{\"hash\":\"00000000000000000000000000000000000000000000000000000000000000ff\",\"kind\":\"sha256\","
			"\"reason\":\"bad map\"}";
		static const char later[] =
			"{\"hash\":\"0000000000000000000000000000000000000000000000000000003115799164\",\"kind\":\"later\","
			"\"reason\":\"a kind this build doesn't know\"}";
		char both[1024];

		CHECK(blocked(entry, "3115799164"));
		CHECK(!blocked(entry, "3663541185"));
		CHECK(!blocked(entry, "115799164"));
		CHECK(!blocked(entry, ""));
		CHECK(!blocked(entry, "31157x9164"));
		CHECK(!blocked(entry, "123456789012345678901"));
		/* (a hash entry is never a Workshop id, and a kind not known is passed over) */
		CHECK(!blocked(sha, "255"));
		CHECK(!blocked(later, "3115799164"));
		snprintf(both, sizeof(both), "%s,%s", sha, entry);
		CHECK(blocked(both, "3115799164"));
		/* (a "workshop" entry that is not an id's digits: the index refused, as
		any wrong entry) */
		CHECK(!blocked("{\"hash\":\"00000000000000000000000000000000000000000000000000000000000000ff\","
			"\"kind\":\"workshop\",\"reason\":\"x\"}", "255"));
		CHECK(!blocked("{\"hash\":\"1000000000000000000000000000000000000000000000000000003115799164\","
			"\"kind\":\"workshop\",\"reason\":\"x\"}", "3115799164"));
		/* (and the sha256 lookups don't take a Workshop entry for theirs) */
		{
			static char document[1024];
			unsigned char hash[MAP_INDEX_HASH_SIZE];
			int index;

			snprintf(document, sizeof(document),
				"{\"map_index\":1,\"serial\":7,\"issued\":1700000000,\"expires\":1900000000,\"refresh\":3600,"
				"\"halt\":false,\"maps\":[],\"blacklist\":[%s]}", entry);
			for (index = 0; index < MAP_INDEX_HASH_SIZE; index++)
				hash[index] = 0;
			hash[26] = 0x00, hash[27] = 0x31, hash[28] = 0x15, hash[29] = 0x79, hash[30] = 0x91, hash[31] = 0x64;
			CHECK(!map_index_blacklisted(document, strlen(document), hash, hash, NULL));
		}
	}
	if (failures)
		printf("%d failures\n", failures);
	return failures ? 1 : 0;
}
