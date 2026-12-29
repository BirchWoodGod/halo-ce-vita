/*
VITA_FOLDER.C

The game folder on the Vita, chosen once at start (vita_folder.h): the
player's choice kept in the data folder's game_folder.txt, else the first
card whose folder has game files (ux0:, uma0:, imc0:), else the first where
that folder exists, else ux0:. Only the C library's calls (newlib's on the
Vita, which take "uma0:..." paths), so the desktop test
(port/vita/tests/vita_folder_test.c) runs the same code in a folder of its
own. From Halo CE Vita v1.1.3 port/vita/host/vita_folder.c.
*/

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "vita_folder.h"

static char folder_chosen[VITA_FOLDER_SIZE] = VITA_FOLDER_HOME;
static char device_chosen[8] = "ux0:";
static char devices_absent[32];

static const char *const choice_words[VITA_FOLDER_CHOICES] = { "auto", "ux0", "uma0", "imc0" };
static const char *const choice_devices[VITA_FOLDER_CHOICES] = { NULL, "ux0:", "uma0:", "imc0:" };

/* a device choice's folder: the data folder's own path on that card */
static const char *choice_folder(int choice)
{
	static char folders[VITA_FOLDER_CHOICES][VITA_FOLDER_SIZE];
	const char *home = VITA_FOLDER_HOME;
	const char *colon = strchr(home, ':');

	if (choice <= VITA_FOLDER_AUTO || choice >= VITA_FOLDER_CHOICES)
		return NULL;
	if (!folders[choice][0])
		snprintf(folders[choice], sizeof(folders[choice]), "%s%s", choice_devices[choice], colon ? colon + 1 : home);
	return folders[choice];
}

const char *vita_folder(void)
{
	return folder_chosen;
}

const char *vita_folder_device(void)
{
	return device_chosen;
}

int vita_folder_is_home(void)
{
	return !strcmp(folder_chosen, VITA_FOLDER_HOME);
}

char *vita_folder_path(char *path, size_t size, const char *name)
{
	if (size)
		snprintf(path, size, "%s/%s", folder_chosen, name);
	return path;
}

void vita_folder_set(const char *folder)
{
	const char *colon;

	snprintf(folder_chosen, sizeof(folder_chosen), "%s", folder && folder[0] ? folder : VITA_FOLDER_HOME);
	colon = strchr(folder_chosen, ':');
	if (colon && colon - folder_chosen < (long)sizeof(device_chosen) - 1)
		snprintf(device_chosen, sizeof(device_chosen), "%.*s", (int)(colon - folder_chosen + 1), folder_chosen);
	else
		snprintf(device_chosen, sizeof(device_chosen), "ux0:");
}

const char *vita_folder_choice_word(int choice)
{
	return choice >= 0 && choice < VITA_FOLDER_CHOICES ? choice_words[choice] : choice_words[VITA_FOLDER_AUTO];
}

int vita_folder_choice_parse(const char *text)
{
	char word[16];
	size_t length = 0;
	int choice;

	if (!text)
		return -1;
	while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n')
		text++;
	while (text[length] && text[length] != ' ' && text[length] != '\t' && text[length] != '\r' && text[length] != '\n' &&
		text[length] != ':' && length < sizeof(word) - 1)
	{
		word[length] = text[length];
		length++;
	}
	word[length] = 0;
	for (choice = 0; choice < VITA_FOLDER_CHOICES; choice++)
		if (!strcasecmp(word, choice_words[choice]))
			return choice;
	return -1;
}

const char *vita_folder_of_choice(int choice)
{
	return choice_folder(choice);
}

const char *vita_folder_device_of_choice(int choice)
{
	return choice > VITA_FOLDER_AUTO && choice < VITA_FOLDER_CHOICES ? choice_devices[choice] : NULL;
}

int vita_folder_card_present(int choice, vita_folder_exists_function exists, void *context)
{
	char data[16];

	if (choice <= VITA_FOLDER_AUTO || choice >= VITA_FOLDER_CHOICES)
		return 0;
	if (choice == VITA_FOLDER_UX0)
		return 1;
	snprintf(data, sizeof(data), "%sdata", choice_devices[choice]);
	return exists(choice_folder(choice), context) || exists(data, context) || exists(choice_devices[choice], context);
}

/* whether the folder has game files: Halo's Xbox maps, levels compiled on a
PC, or a Halo 2 or Halo 3 maps folder the PC sent (setup/setup_games.c's) */
int vita_folder_has_game_files(int choice, vita_folder_exists_function exists, void *context)
{
	static const char *const files[] = { "maps/ui.map", "vitamaps", "maps_halo2_xbox", "maps_halo2_mcc", "maps_halo3_xbox360",
		"maps_halo3_mcc", "maps_halo3" };
	const char *folder = choice_folder(choice);
	char path[160];
	unsigned int index;

	if (!folder)
		return 0;
	for (index = 0; index < sizeof(files) / sizeof(files[0]); index++)
	{
		snprintf(path, sizeof(path), "%s/%s", folder, files[index]);
		if (exists(path, context))
			return 1;
	}
	return 0;
}

static void say(char *why, size_t size, const char *text)
{
	if (why && size)
		snprintf(why, size, "%s", text);
}

int vita_folder_choose(int choice, vita_folder_exists_function exists, void *context, char *folder, size_t folder_size,
	char *why, size_t why_size)
{
	char line[256];
	const char *note = "";
	int index;

	if (choice > VITA_FOLDER_AUTO && choice < VITA_FOLDER_CHOICES)
	{
		/* (the player's: kept while its card is there; the folder itself is made at start) */
		if (vita_folder_card_present(choice, exists, context))
		{
			if (folder && folder_size)
				snprintf(folder, folder_size, "%s", choice_folder(choice));
			snprintf(line, sizeof(line), "chosen by the player (game folder: %s)", choice_words[choice]);
			say(why, why_size, line);
			return choice;
		}
		note = " (the game folder chosen is on a card that is not there)";
	}
	/* auto: the first with game files */
	for (index = VITA_FOLDER_UX0; index < VITA_FOLDER_CHOICES; index++)
	{
		if (vita_folder_has_game_files(index, exists, context))
		{
			if (folder && folder_size)
				snprintf(folder, folder_size, "%s", choice_folder(index));
			snprintf(line, sizeof(line), "auto: game files are there%s", note);
			say(why, why_size, line);
			return index;
		}
	}
	/* then the first folder that exists (made by hand, or by an earlier start) */
	for (index = VITA_FOLDER_UX0; index < VITA_FOLDER_CHOICES; index++)
	{
		if (exists(choice_folder(index), context))
		{
			if (folder && folder_size)
				snprintf(folder, folder_size, "%s", choice_folder(index));
			snprintf(line, sizeof(line), "auto: no card has game files yet; this folder exists%s", note);
			say(why, why_size, line);
			return index;
		}
	}
	if (folder && folder_size)
		snprintf(folder, folder_size, "%s", choice_folder(VITA_FOLDER_UX0));
	snprintf(line, sizeof(line), "auto: no game folder on any card yet: a new install on ux0:%s", note);
	say(why, why_size, line);
	return VITA_FOLDER_UX0;
}

int vita_folder_choice_read(void)
{
	FILE *file = fopen(VITA_FOLDER_CHOICE_FILE, "r");
	char text[64];
	int choice = VITA_FOLDER_AUTO;

	if (!file)
		return VITA_FOLDER_AUTO;
	if (fgets(text, sizeof(text), file))
	{
		choice = vita_folder_choice_parse(text);
		if (choice < 0)
			choice = VITA_FOLDER_AUTO;
	}
	fclose(file);
	return choice;
}

int vita_folder_choice_write(int choice)
{
	char temporary[sizeof(VITA_FOLDER_CHOICE_FILE) + 8];
	FILE *file;
	int ok;

	if (choice <= VITA_FOLDER_AUTO || choice >= VITA_FOLDER_CHOICES)
	{
		remove(VITA_FOLDER_CHOICE_FILE);
		return 1;
	}
	snprintf(temporary, sizeof(temporary), "%s.new", VITA_FOLDER_CHOICE_FILE);
	if (!(file = fopen(temporary, "w")))
		return 0;
	ok = fprintf(file, "%s\n", choice_words[choice]) > 0;
	ok = fclose(file) == 0 && ok;
	if (!ok)
	{
		remove(temporary);
		return 0;
	}
	/* (newlib's rename on the Vita does not replace a file) */
	remove(VITA_FOLDER_CHOICE_FILE);
	if (rename(temporary, VITA_FOLDER_CHOICE_FILE) != 0)
	{
		remove(temporary);
		return 0;
	}
	return 1;
}

void vita_folder_absent_set(const char *absent)
{
	snprintf(devices_absent, sizeof(devices_absent), "%s", absent ? absent : "");
}

/* whether the path is on a device the test's list names */
static int on_absent_device(const char *path)
{
	const char *colon = strchr(path, ':');
	const char *at = devices_absent;
	size_t length;

	if (!colon || !devices_absent[0])
		return 0;
	length = (size_t)(colon - path);
	while (*at)
	{
		size_t word = strcspn(at, ", :");

		if (word == length && !strncasecmp(at, path, length))
			return 1;
		at += word;
		at += strspn(at, ", :");
	}
	return 0;
}

int vita_folder_path_exists(const char *path, void *context)
{
	struct stat status;
	size_t length = strlen(path);

	(void)context;
	if (on_absent_device(path))
		return 0;
	if (stat(path, &status) == 0)
		return 1;
	/* (a device's root, "uma0:": its folder opened, as VitaShell lists it) */
	if (length && path[length - 1] == ':')
	{
		DIR *directory = opendir(path);

		if (directory)
		{
			closedir(directory);
			return 1;
		}
	}
	return 0;
}

int vita_folder_start(int asked, char *why, size_t why_size)
{
	char folder[VITA_FOLDER_SIZE], data[16], reason[256];
	const int from_file = asked < 0;
	int chosen;

	if (from_file)
		asked = vita_folder_choice_read();
	chosen = vita_folder_choose(asked, vita_folder_path_exists, NULL, folder, sizeof(folder), reason, sizeof(reason));
	if (chosen != VITA_FOLDER_UX0)
	{
		/* (a card's data folder made when the player named a card without one) */
		snprintf(data, sizeof(data), "%sdata", choice_devices[chosen]);
		mkdir(data, 0777);
		mkdir(folder, 0777);
	}
	vita_folder_set(folder);
	if (why && why_size)
		snprintf(why, why_size, "%s (%s)", reason, !from_file ? "HALO_GAME_FOLDER" : asked == VITA_FOLDER_AUTO ?
			"game folder: auto" : VITA_FOLDER_CHOICE_FILE);
	return chosen;
}
