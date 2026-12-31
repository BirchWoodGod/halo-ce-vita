/*
TITLE_PROFILE.C

A player's profile for each Halo game: title_profile.h.
*/

#if defined(HALO_GAME_BROWSER) || defined(HALO_HALO2)

#include "cseries.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "game/game.h"
#include "saved games/player_profile.h"
#include "title_profile.h"

void platform_log(char const *format, ...);

enum
{
	TITLE_PROFILE_LINES = 64,
	TITLE_PROFILE_LINE = 256
};

static boolean title_profile_path(long player_profile_index, char *path, size_t size)
{
	char directory[256];
	size_t length;

	directory[0] = 0;
	if (player_profile_index == NONE || !player_profile_get_enclosing_directory_path(player_profile_index, directory) ||
		!directory[0])
	{
		return FALSE;
	}
	length = strlen(directory);
	snprintf(path, size, "%s%stitles.txt", directory, directory[length - 1] == '\\' || directory[length - 1] == '/' ? "" : "\\");
	return TRUE;
}

/* the file as it was last read, kept: a game asks for a player's fields every tick (the appearance its
network sends), and each ask found the profile's folder and read the file again - on a memory card about 0.2 s
of every tick. Read again for another profile, after a write here (title_profile_set), and outside a game - where
profiles are made, renamed and deleted - once it is two seconds old */
static struct
{
	volatile long lock;
	boolean valid;
	long player_profile_index;
	long count;
	time_t read_at;
	char lines[TITLE_PROFILE_LINES][TITLE_PROFILE_LINE];
} title_profile_kept;

static long title_profile_read_file(long player_profile_index, char lines[TITLE_PROFILE_LINES][TITLE_PROFILE_LINE])
{
	char path[300];
	FILE *file;
	long count = 0;

	if (!title_profile_path(player_profile_index, path, sizeof(path)) || !(file = fopen(path, "rb")))
		return 0;
	while (count < TITLE_PROFILE_LINES && fgets(lines[count], TITLE_PROFILE_LINE, file))
	{
		size_t length = strlen(lines[count]);

		while (length > 0 && (lines[count][length - 1] == '\n' || lines[count][length - 1] == '\r'))
			lines[count][--length] = 0;
		if (length > 0 && lines[count][0] != '#')
			count++;
	}
	fclose(file);
	return count;
}

/* the file's lines read (their count; 0 with no file) */
static long title_profile_read(long player_profile_index, char lines[TITLE_PROFILE_LINES][TITLE_PROFILE_LINE])
{
	time_t now = time(NULL);
	long count;

	if (player_profile_index == NONE)
		return 0;
	while (__sync_lock_test_and_set(&title_profile_kept.lock, 1))
		;
	if (!title_profile_kept.valid || title_profile_kept.player_profile_index != player_profile_index ||
		(!game_in_progress() && (now < title_profile_kept.read_at || now - title_profile_kept.read_at >= 2)))
	{
		title_profile_kept.valid = FALSE;
		title_profile_kept.count = title_profile_read_file(player_profile_index, title_profile_kept.lines);
		title_profile_kept.player_profile_index = player_profile_index;
		title_profile_kept.read_at = now;
		title_profile_kept.valid = TRUE;
	}
	count = title_profile_kept.count;
	if (count > 0)
		memcpy(lines, title_profile_kept.lines, (size_t)count * TITLE_PROFILE_LINE);
	__sync_lock_release(&title_profile_kept.lock);
	return count;
}

/* (after a write: the next ask reads the file) */
static void title_profile_forget(void)
{
	while (__sync_lock_test_and_set(&title_profile_kept.lock, 1))
		;
	title_profile_kept.valid = FALSE;
	__sync_lock_release(&title_profile_kept.lock);
}

/* the line's value when it is the game's field's, else NULL */
static char const *title_profile_match(char const *line, int title, char const *field)
{
	char prefix[96];
	size_t length;

	snprintf(prefix, sizeof(prefix), "%d %s ", title, field);
	length = strlen(prefix);
	return !strncmp(line, prefix, length) ? line + length : NULL;
}

boolean title_profile_get(long player_profile_index, int title, char const *field, char *value, size_t size)
{
	static char lines[TITLE_PROFILE_LINES][TITLE_PROFILE_LINE];
	long count = title_profile_read(player_profile_index, lines), k;

	for (k = 0; k < count; k++)
	{
		char const *found = title_profile_match(lines[k], title, field);

		if (found)
		{
			snprintf(value, size, "%s", found);
			return TRUE;
		}
	}
	return FALSE;
}

boolean title_profile_exists(long player_profile_index, int title)
{
	static char lines[TITLE_PROFILE_LINES][TITLE_PROFILE_LINE];
	long count = title_profile_read(player_profile_index, lines), k;
	char prefix[16];

	snprintf(prefix, sizeof(prefix), "%d ", title);
	for (k = 0; k < count; k++)
	{
		if (!strncmp(lines[k], prefix, strlen(prefix)))
			return TRUE;
	}
	return FALSE;
}

/* (the profile's name, as plain text: what the game's own profile is called) */
static void title_profile_name(long player_profile_index, char *name, size_t size)
{
	struct player_profile profile;
	size_t k;

	name[0] = 0;
	if (!player_profile_get(player_profile_index, &profile))
		return;
	for (k = 0; k + 1 < size && k < MAXIMUM_PLAYER_PROFILE_NAME_LENGTH && profile.player_name[k]; k++)
		name[k] = profile.player_name[k] >= 0x20 && profile.player_name[k] < 0x80 ? (char)profile.player_name[k] : '?';
	name[k] = 0;
}

boolean title_profile_name_get(long player_profile_index, int title, char *name, size_t size)
{
	name[0] = 0;
	if (player_profile_index == NONE)
		return FALSE;
	if (title_profile_get(player_profile_index, title, "name", name, size) && name[0])
		return TRUE;
	title_profile_name(player_profile_index, name, size);
	return name[0] != 0;
}

boolean title_profile_set(long player_profile_index, int title, char const *field, char const *value)
{
	static char lines[TITLE_PROFILE_LINES][TITLE_PROFILE_LINE];
	char path[300];
	long count, k;
	boolean replaced = FALSE, named = FALSE;
	FILE *file;

	if (!title_profile_path(player_profile_index, path, sizeof(path)))
		return FALSE;
	count = title_profile_read(player_profile_index, lines);
	for (k = 0; k < count; k++)
	{
		if (title_profile_match(lines[k], title, field))
		{
			snprintf(lines[k], TITLE_PROFILE_LINE, "%d %s %s", title, field, value);
			replaced = TRUE;
		}
		if (title_profile_match(lines[k], title, "name"))
			named = TRUE;
	}
	/* (the game's first field: the name the profile had, kept with it) */
	if (!named && strcmp(field, "name") && count < TITLE_PROFILE_LINES)
	{
		char name[64];

		title_profile_name(player_profile_index, name, sizeof(name));
		snprintf(lines[count++], TITLE_PROFILE_LINE, "%d name %s", title, name);
		platform_log("title profile: a profile for title %d made, named \"%s\"", title, name);
	}
	if (!replaced)
	{
		if (count >= TITLE_PROFILE_LINES)
			return FALSE;
		snprintf(lines[count++], TITLE_PROFILE_LINE, "%d %s %s", title, field, value);
	}
	if (!(file = fopen(path, "wb")))
	{
		platform_log("title profile: %s not written", path);
		return FALSE;
	}
	fprintf(file, "# each game's profile: <Delta title> <field> <value>\n");
	for (k = 0; k < count; k++)
		fprintf(file, "%s\n", lines[k]);
	fclose(file);
	title_profile_forget();
	return TRUE;
}

#endif
