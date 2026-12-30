/*
H3_LEVEL_NAMES.C

A Halo 3 level's display name from its own maps\info\<file>.mapinfo
(h3_level_names.h). The file is a BLF: its "levl" chunk at 0x30 holds the
level's names, one per language, 32 UTF-16 big-endian characters each,
English first at 0x44 - the same on MCC's files and the Xbox 360's. MCC's
three later levels (Edge, Icebox, Waterfall) hold "$..." string keys in
place of names: those are named as MCC's menus name them.

Read once a level and kept; a file is never written.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- headers */

#include "h3_level_names.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

/* ---------- constants */

enum
{
	LEVEL_NAMES_KEPT = 64,
	LEVEL_FILE_SIZE = 48,
	LEVEL_NAME_SIZE = 3 * 32 + 1,
	/* (the "levl" chunk's English name: 32 UTF-16 characters) */
	MAPINFO_CHUNK = 0x30,
	MAPINFO_NAME = 0x44,
	MAPINFO_NAME_CHARACTERS = 32,
};

/* (Halo 3 mode's maps folder: h3_level.h's H3_MAPS_FOLDER) */
#define LEVEL_INFO_FOLDER "d:\\maps_halo3\\info\\"

/* ---------- globals */

static struct
{
	long count;
	struct
	{
		char file[LEVEL_FILE_SIZE];
		char name[LEVEL_NAME_SIZE];
	} kept[LEVEL_NAMES_KEPT];
} h3_level_names;

/* ---------- private code */

/* the file name at the end of a level's path, no extension */
static void level_file(char const *level, char *file, size_t size)
{
	char const *slash = strrchr(level, '\\');
	char const *other = strrchr(level, '/');
	size_t length;

	if (other && (!slash || other > slash))
		slash = other;
	snprintf(file, size, "%s", slash ? slash + 1 : level);
	length = strlen(file);
	if (length > 4 && !strcasecmp(file + length - 4, ".map"))
		file[length - 4] = 0;
}

/* UTF-16 big-endian to UTF-8, up to the first 0 */
static void utf8_from_be16(unsigned char const *source, long characters, char *out, size_t size)
{
	size_t used = 0;
	long k;

	for (k = 0; k < characters; k++)
	{
		unsigned int c = ((unsigned int)source[2 * k] << 8) | source[2 * k + 1];

		if (!c)
			break;
		if (c < 0x80 && used + 1 < size)
			out[used++] = (char)c;
		else if (c < 0x800 && used + 2 < size)
		{
			out[used++] = (char)(0xC0 | (c >> 6));
			out[used++] = (char)(0x80 | (c & 0x3F));
		}
		else if (c >= 0x800 && (c < 0xD800 || c > 0xDFFF) && used + 3 < size)
		{
			out[used++] = (char)(0xE0 | (c >> 12));
			out[used++] = (char)(0x80 | ((c >> 6) & 0x3F));
			out[used++] = (char)(0x80 | (c & 0x3F));
		}
	}
	out[used] = 0;
}

static void level_name_read(char const *file, char *name, size_t size)
{
	static char const *const keyed[][2] = { { "s3d_edge", "Edge" }, { "s3d_turf", "Icebox" }, { "s3d_waterfall", "Waterfall" } };
	unsigned char data[MAPINFO_NAME + 2 * MAPINFO_NAME_CHARACTERS];
	char path[160];
	FILE *stream;
	size_t k;

	name[0] = 0;
	snprintf(path, sizeof(path), LEVEL_INFO_FOLDER "%s.mapinfo", file);
	if (!(stream = fopen(path, "rb")))
		return;
	if (fread(data, 1, sizeof(data), stream) == sizeof(data) && !memcmp(data + MAPINFO_CHUNK, "levl", 4))
		utf8_from_be16(data + MAPINFO_NAME, MAPINFO_NAME_CHARACTERS, name, size);
	fclose(stream);
	if (name[0] == '$')
	{
		name[0] = 0;
		for (k = 0; k < sizeof(keyed) / sizeof(keyed[0]); k++)
			if (!strcasecmp(keyed[k][0], file))
				snprintf(name, size, "%s", keyed[k][1]);
	}
}

/* ---------- public code */

char const *h3_level_display_name(char const *level)
{
	char file[LEVEL_FILE_SIZE];
	long k;

	if (!level || !level[0])
		return NULL;
	level_file(level, file, sizeof(file));
	for (k = 0; k < h3_level_names.count; k++)
		if (!strcasecmp(h3_level_names.kept[k].file, file))
			return h3_level_names.kept[k].name[0] ? h3_level_names.kept[k].name : NULL;
	if (h3_level_names.count >= LEVEL_NAMES_KEPT)
		return NULL;
	k = h3_level_names.count++;
	snprintf(h3_level_names.kept[k].file, sizeof(h3_level_names.kept[k].file), "%s", file);
	level_name_read(file, h3_level_names.kept[k].name, sizeof(h3_level_names.kept[k].name));
	return h3_level_names.kept[k].name[0] ? h3_level_names.kept[k].name : NULL;
}

int h3_level_is_main_menu(char const *level)
{
	char file[LEVEL_FILE_SIZE];

	if (!level || !level[0])
		return 0;
	level_file(level, file, sizeof(file));
	return !strcasecmp(file, "mainmenu");
}
