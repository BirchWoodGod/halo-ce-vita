/*
SPV3_INITC.C

SPV3 mode's start (port/common/modes/spv3/game/spv3_mode.c): SPV3's initc.txt, as SPV3's
launcher has the game run it.

SPV3's launcher (HXE, its source zlib-licensed: Kernel.cs, doc/initc.txt,
doc/resume.txt) starts the game with OpenSauce, which runs initc.txt, the
launcher's file of console commands, beside the game: its settings, the
difficulty, and the mission SPV3's menus' CONTINUE resumes (a global its
menus' start-up script reads). Before each start the launcher rewrites the
mission and difficulty from player 1's last profile's checkpoint
(lastprof.txt, then that profile's savegame.bin), as its campaign table
(spv33.xml) names them: the global, each mission's checkpoint map and its
value, each difficulty's number and its word. A checkpoint of no mission in
the table, a mission without a value, or none at all, starts the table's
first mission at its first difficulty. Without it the global is never set
and CONTINUE waits on its RESUMING box with nothing to load.

Here initc.txt runs from maps_spv3 after init.txt, as console_startup runs
init.txt (console_execute_initial_commands), and the launcher's two lines
after it, so the file the player has is never written. */

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "spv3_mode.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(HALO_MAP_LIST) && defined(HALO_64BIT) && !defined(HALO_WINDOW_TRANSLATED) && \
	!defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE)
#include "hs/hs.h"
#include "main/console.h"
#include "saved games/game_state.h"
#include "saved games/saved_game_files.h"
#include "tag_files/files.h"

/* the text of the first <tag>...</tag> from text up to end into value (a
plain word: letters, digits, '_' and '-'), and where it ends; NULL if none */
static char const *spv3_initc_element(
	char const *text,
	char const *end,
	char const *tag,
	char *value,
	long size)
{
	char open[32];
	char close[32];
	char const *start;
	char const *stop;
	long length;

	snprintf(open, sizeof(open), "<%s>", tag);
	snprintf(close, sizeof(close), "</%s>", tag);
	start = strstr(text, open);
	if (!start || start >= end)
		return NULL;
	start += strlen(open);
	stop = strstr(start, close);
	if (!stop || stop > end)
		return NULL;
	while (start < stop && (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n'))
		start++;
	while (stop > start && (stop[-1] == ' ' || stop[-1] == '\t' || stop[-1] == '\r' || stop[-1] == '\n'))
		stop--;
	length = (long)(stop - start);
	if (length <= 0 || length >= size || (long)strspn(start, "abcdefghijklmnopqrstuvwxyz"
		"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") < length)
	{
		return NULL;
	}
	memcpy(value, start, (size_t)length);
	value[length] = 0;
	return stop + strlen(close);
}

/* the launcher's resume: the global's line and the difficulty's, from the
table and the checkpoint (map, its file's name; difficulty, its number; map
"" for none) */
static void spv3_initc_resume(
	char const *table,
	char const *map,
	short difficulty)
{
	char const *block;
	char const *block_end;
	char global[32];
	char enabled[8];
	char value[32];
	char word[32];
	char mission[32] = "";
	char first_mission[32] = "";
	char level[32] = "";
	char first_level[32] = "";
	char command[96];
	boolean found = FALSE;

	/* (<Resume>: whether the mod resumes, and its global) */
	block = strstr(table, "<Resume>");
	block_end = block ? strstr(block, "</Resume>") : NULL;
	if (!block_end || !spv3_initc_element(block, block_end, "Enabled", enabled, sizeof(enabled)) ||
		_stricmp(enabled, "true") || !spv3_initc_element(block, block_end, "Initiation", global, sizeof(global)))
	{
		spv3_mode_log("initc.txt: the campaign table names no resume global: CONTINUE resumes nothing");
		return;
	}
	/* (<Mission>: its checkpoint map, <Value>, and its value, <Initiation>) */
	for (block = strstr(table, "<Mission>"); block; block = strstr(block_end, "<Mission>"))
	{
		block_end = strstr(block, "</Mission>");
		if (!block_end)
			break;
		if (!spv3_initc_element(block, block_end, "Value", value, sizeof(value)))
			continue;
		if (!spv3_initc_element(block, block_end, "Initiation", word, sizeof(word)))
			word[0] = 0;
		if (!first_mission[0] && word[0])
			snprintf(first_mission, sizeof(first_mission), "%s", word);
		if (map[0] && !_stricmp(value, map))
		{
			found = TRUE;
			snprintf(mission, sizeof(mission), "%s", word);
		}
	}
	/* (<Difficulty>: its number, <Value>, and its word, <Initiation>) */
	for (block = strstr(table, "<Difficulty>"); block; block = strstr(block_end, "<Difficulty>"))
	{
		block_end = strstr(block, "</Difficulty>");
		if (!block_end)
			break;
		if (!spv3_initc_element(block, block_end, "Value", value, sizeof(value)) ||
			!spv3_initc_element(block, block_end, "Initiation", word, sizeof(word)))
		{
			continue;
		}
		if (!first_level[0])
			snprintf(first_level, sizeof(first_level), "%s", word);
		if (atoi(value) == difficulty)
			snprintf(level, sizeof(level), "%s", word);
	}
	/* (no checkpoint, one of no mission in the table, or one without a
	value: the first mission at the first difficulty) */
	if (!found || !mission[0])
	{
		snprintf(mission, sizeof(mission), "%s", first_mission);
		snprintf(level, sizeof(level), "%s", first_level);
	}
	if (!mission[0] || !level[0])
	{
		spv3_mode_log("initc.txt: the campaign table has no mission or difficulty to resume");
		return;
	}
	snprintf(command, sizeof(command), "set %s %s", global, mission);
	hs_compile_and_evaluate(command);
	snprintf(command, sizeof(command), "game_difficulty_set %s", level);
	hs_compile_and_evaluate(command);
	spv3_mode_log("initc.txt: CONTINUE resumes %s (%s %s, %s)", found && map[0] ? "the checkpoint's mission" :
		"from the start", global, mission, level);
}

void spv3_mode_run_initc(
	void)
{
	char path[64];
	char directory[MAXIMUM_FILENAME_LENGTH + 1];
	char map[32] = "";
	char table[16384];
	struct game_state_header header;
	short difficulty = 0;
	FILE *file;
	size_t length;

	if (!spv3_mode_active())
		return;
	spv3_mode_log("its profiles and saved games are in the save root's %s folder", SPV3_MODE_SAVE_FOLDER);
	snprintf(path, sizeof(path), "d:\\%s\\initc.txt", SPV3_MODE_FOLDER);
	file = fopen(path, "r");
	if (file)
		fclose(file);
	else
	{
		spv3_mode_log("initc.txt: not in %s: CONTINUE resumes nothing", SPV3_MODE_FOLDER);
		return;
	}
	console_execute_initial_commands(path);
	snprintf(path, sizeof(path), "d:\\%s\\spv33.xml", SPV3_MODE_FOLDER);
	file = fopen(path, "rb");
	if (!file)
	{
		spv3_mode_log("initc.txt: run; no spv33.xml in %s, so its own mission stays", SPV3_MODE_FOLDER);
		return;
	}
	length = fread(table, 1, sizeof(table) - 1, file);
	fclose(file);
	table[length] = 0;
	/* (player 1's last profile's saved game: its map's file name, as the
	launcher reads savegame.bin's, unchecked as it reads it; one never
	written names no map) */
	if (saved_game_file_retrieve_player1_last_used_profile_directory(directory) &&
		game_state_read_persistent_storage_header_in(directory, &header, sizeof(header)))
	{
		char const *leaf = header.map_name;
		char const *cursor;
		size_t leaf_length;

		for (cursor = header.map_name; *cursor; cursor++)
		{
			if (*cursor == '\\' || *cursor == '/')
				leaf = cursor + 1;
		}
		leaf_length = strcspn(leaf, "@.");
		if (leaf_length < sizeof(map))
		{
			memcpy(map, leaf, leaf_length);
			map[leaf_length] = 0;
		}
		difficulty = header.difficulty;
	}
	spv3_initc_resume(table, map, difficulty);
}

#else

void spv3_mode_run_initc(
	void)
{
	return;
}

#endif
