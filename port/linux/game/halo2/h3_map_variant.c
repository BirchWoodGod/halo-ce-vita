/*
H3_MAP_VARIANT.C

Halo 3's map variants (h3_map_variant.h): what a Forge session saves of a map - which of the
scenario's objects were moved or removed, and the objects added -, read from the player's own
files and laid over the map's scenario, so a game is played on the variant.

The file, as the files themselves read (each fact checked against the maps' scenarios: the
scenario objects' kinds, places and multiplayer settings):

- chunks: a 4-character name, the chunk's size, a major and a minor version (big-endian); the
  variant is the 'mvar' chunk.
- the chunk's bytes are a stream of bits, the most significant of each byte first:
  - 64 an id; the title, up to 16 16-bit characters, ended by a zero; the description, up to 128
    bytes, ended by a zero; the author, up to 16; 5 the file's type; 1; 64, 64, 64; 32, 32; 32 the
    map's id; 4; 3; 16; 64
  - 8 the version (13); 32 a checksum; 10 the scenario's objects; 10 the objects in the file; 9 the
    quotas; 32 the map's id; 1; 6 floats, the box positions are counted in (x least, x most, y, z);
    4; 2 floats, the budget and what is spent
  - each object: 1 it is in use, and then: 16 flags; 32 its quota (-1: none); 1 it has a parent,
    and then 64; 1 it has a place, and then: 3 x 16 its position in the box; 1 its up is the
    world's, or else 19 its up (8, 8 and 3: one of a cube's faces - the axis x, y or z, the first
    three faces up it, the last three down it - and where on the face: the other two axes' parts,
    the higher axis's first); 8 its turn about its up; 8 its type; 8 symmetry flags; 16 the game
    types it is for; 8 a number shared with others (a teleporter's channel, a hill's order); 8 its
    spawn seconds; 8 its team; 8 its boundary's shape and then 16 for each of the shape's sizes
    (a sphere's width; a cylinder's width, top and bottom; a box's width, length, top and bottom:
    65535 is 60 world units)
  - 14 x 9: where each type's objects start
  - each quota: 32 the object (a palette and an index in it), 8 the least, 8 the most, 8 how many
    there are, 8 the most allowed, a float the price

The scenario's own objects are the first of the file's, in the scenario's order: its vehicle,
weapon, equipment, scenery and crate placements. A file whose count differs from the map's, or
whose objects are not the map's kinds, was saved on another version of the map: refused.
*/

#include <ctype.h>
#ifndef _WIN32
#include <dirent.h>
#endif
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "h3_map_variant.h"
#include "h3_cache.h"
#ifdef _WIN32
#include "cseries_windows.h"
#endif

/* (the C heap's calls, as h3_cache.c's: the blocks here are never the engine's debug heap's, whose free halts on a block it did not give) */
#undef malloc
#undef calloc
#undef realloc
#undef free
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space, as every Halo 2 mode unit's) */

void platform_log(const char *format, ...);
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);

/* ---------- the file */

struct bits
{
	unsigned char const *data;
	unsigned long long at, end;
	boolean overrun;
};

static unsigned long long bits_read(struct bits *b, int count)
{
	unsigned long long value = 0;

	if (b->overrun || b->at + (unsigned)count > b->end)
	{
		b->overrun = TRUE;
		return 0;
	}
	while (count-- > 0)
	{
		value = (value << 1) | ((b->data[b->at >> 3] >> (7 - (b->at & 7))) & 1);
		b->at++;
	}
	return value;
}

static float bits_float(struct bits *b)
{
	unsigned int word = (unsigned int)bits_read(b, 32);
	float value;

	memcpy(&value, &word, sizeof(value));
	return value;
}

static unsigned long file_be32(unsigned char const *p)
{
	return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) | ((unsigned long)p[2] << 8) | p[3];
}

static void normalize3(float *v)
{
	float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);

	if (length > 0.000001f)
	{
		v[0] /= length; v[1] /= length; v[2] /= length;
	}
}

/* (an object's up and its turn about it: its forward and up axes) */
static void axes_read(boolean up_default, unsigned long up_code, unsigned turn, float *forward, float *up)
{
	float reference[3], side[3];
	float angle = (float)turn / 255.0f * 6.28318530718f - 3.14159265359f;
	int k;

	up[0] = 0.0f; up[1] = 0.0f; up[2] = 1.0f;
	if (!up_default)
	{
		float a = (float)((up_code >> 11) & 0xFF) / 127.5f - 1.0f;
		float b = (float)((up_code >> 3) & 0xFF) / 127.5f - 1.0f;
		unsigned face = (unsigned)(up_code & 7);
		int major = (int)(face % 3);
		int low = major == 0 ? 1 : 0, high = major == 2 ? 1 : 2;

		up[major] = face < 3 ? 1.0f : -1.0f;
		up[high] = a;
		up[low] = b;
		normalize3(up);
	}
	if (fabsf(up[0]) >= fabsf(up[1]))
	{
		reference[0] = up[2]; reference[1] = 0.0f; reference[2] = -up[0];
	}
	else
	{
		reference[0] = 0.0f; reference[1] = up[2]; reference[2] = -up[1];
	}
	normalize3(reference);
	side[0] = up[1] * reference[2] - up[2] * reference[1];
	side[1] = up[2] * reference[0] - up[0] * reference[2];
	side[2] = up[0] * reference[1] - up[1] * reference[0];
	for (k = 0; k < 3; k++)
		forward[k] = cosf(angle) * reference[k] + sinf(angle) * side[k];
}

boolean h3_map_variant_read(
	unsigned char const *data,
	unsigned long size,
	struct h3_map_variant *variant,
	char *why,
	long why_size)
{
	unsigned long at = 0;
	struct bits b;
	long i;
	int k;

	memset(variant, 0, sizeof(*variant));
	if (why && why_size > 0)
		why[0] = 0;
	/* the variant's chunk */
	for (;;)
	{
		unsigned long chunk_size;

		if (at + 12 > size)
		{
			snprintf(why, (size_t)why_size, "it has no map variant chunk");
			return FALSE;
		}
		chunk_size = file_be32(data + at + 4);
		if (chunk_size < 12 || chunk_size > size - at)
		{
			snprintf(why, (size_t)why_size, "a chunk's size is past the file's end");
			return FALSE;
		}
		if (!memcmp(data + at, "mvar", 4))
		{
			b.data = data;
			b.at = (unsigned long long)(at + 12) * 8;
			b.end = (unsigned long long)(at + chunk_size) * 8;
			b.overrun = FALSE;
			break;
		}
		at += chunk_size;
	}
	bits_read(&b, 64);
	for (i = 0, k = 0; i < 16; i++)
	{
		unsigned c = (unsigned)bits_read(&b, 16);

		if (!c)
			break;
		/* (the title as plain text: what a list shows and a name is matched to) */
		variant->title[k++] = c >= 0x20 && c < 0x7F ? (char)c : '?';
	}
	variant->title[k] = 0;
	for (i = 0; i < 128; i++)
	{
		if (!bits_read(&b, 8))
			break;
	}
	for (i = 0, k = 0; i < 16; i++)
	{
		unsigned c = (unsigned)bits_read(&b, 8);

		if (!c)
			break;
		variant->author[k++] = c >= 0x20 && c < 0x7F ? (char)c : '?';
	}
	variant->author[k] = 0;
	bits_read(&b, 5); bits_read(&b, 1); bits_read(&b, 64); bits_read(&b, 64); bits_read(&b, 64);
	bits_read(&b, 32); bits_read(&b, 32); bits_read(&b, 32); bits_read(&b, 4); bits_read(&b, 3);
	bits_read(&b, 16); bits_read(&b, 64);
	k = (int)bits_read(&b, 8);
	if (b.overrun || k != H3_MAP_VARIANT_VERSION)
	{
		snprintf(why, (size_t)why_size, "its version is %d, not %d", k, H3_MAP_VARIANT_VERSION);
		return FALSE;
	}
	bits_read(&b, 32);
	variant->scenario_count = (long)bits_read(&b, 10);
	variant->object_count = (long)bits_read(&b, 10);
	variant->quota_count = (long)bits_read(&b, 9);
	variant->map_id = (unsigned long)bits_read(&b, 32);
	bits_read(&b, 1);
	for (k = 0; k < 6; k++)
		variant->bounds[k] = bits_float(&b);
	bits_read(&b, 4);
	variant->budget = bits_float(&b);
	variant->spent = bits_float(&b);
	if (b.overrun || variant->object_count > H3_MAP_VARIANT_MAXIMUM_OBJECTS || variant->scenario_count > variant->object_count ||
		variant->quota_count > H3_MAP_VARIANT_MAXIMUM_QUOTAS)
	{
		snprintf(why, (size_t)why_size, "its counts are not a map variant's (%ld objects, %ld the scenario's, %ld quotas)",
			variant->object_count, variant->scenario_count, variant->quota_count);
		return FALSE;
	}
	for (k = 0; k < 6; k++)
	{
		if (!(variant->bounds[k] > -100000.0f && variant->bounds[k] < 100000.0f))
		{
			snprintf(why, (size_t)why_size, "its bounds are not numbers");
			return FALSE;
		}
	}
	for (i = 0; i < variant->object_count; i++)
	{
		struct h3_map_variant_object *o = &variant->objects[i];

		if (!bits_read(&b, 1))
			continue;
		o->exists = TRUE;
		o->flags = (unsigned short)bits_read(&b, 16);
		o->quota = (long)(int)(unsigned int)bits_read(&b, 32);
		if (bits_read(&b, 1))
			bits_read(&b, 64);
		if (bits_read(&b, 1))
		{
			boolean up_default;
			unsigned long up_code = 0;
			unsigned turn;
			unsigned sizes[4] = { 0, 0, 0, 0 };

			o->placed = TRUE;
			for (k = 0; k < 3; k++)
			{
				float part = (float)bits_read(&b, 16) / 65535.0f;

				o->position[k] = variant->bounds[2 * k] + (variant->bounds[2 * k + 1] - variant->bounds[2 * k]) * part;
			}
			up_default = bits_read(&b, 1) != 0;
			if (!up_default)
				up_code = (unsigned long)bits_read(&b, 19);
			turn = (unsigned)bits_read(&b, 8);
			if (!up_default && (up_code & 7) > 5)
			{
				snprintf(why, (size_t)why_size, "object %ld's up is none this reads", i);
				return FALSE;
			}
			axes_read(up_default, up_code, turn, o->forward, o->up);
			o->type = (unsigned char)bits_read(&b, 8);
			o->mp_flags = (unsigned char)bits_read(&b, 8);
			o->engines = (unsigned short)bits_read(&b, 16);
			o->shared = (unsigned char)bits_read(&b, 8);
			o->spawn_seconds = (unsigned char)bits_read(&b, 8);
			o->team = (unsigned char)bits_read(&b, 8);
			o->shape = (unsigned char)bits_read(&b, 8);
			if (o->shape > 3)
			{
				snprintf(why, (size_t)why_size, "object %ld's shape is %d: none this reads", i, o->shape);
				return FALSE;
			}
			for (k = 0; k < (o->shape == 1 ? 1 : o->shape == 2 ? 3 : o->shape == 3 ? 4 : 0); k++)
				sizes[k] = (unsigned)bits_read(&b, 16);
			o->width = (float)sizes[0] * 60.0f / 65535.0f;
			if (o->shape == 2)
			{
				o->top = (float)sizes[1] * 60.0f / 65535.0f;
				o->bottom = (float)sizes[2] * 60.0f / 65535.0f;
			}
			else if (o->shape == 3)
			{
				o->length = (float)sizes[1] * 60.0f / 65535.0f;
				o->top = (float)sizes[2] * 60.0f / 65535.0f;
				o->bottom = (float)sizes[3] * 60.0f / 65535.0f;
			}
		}
		if (b.overrun)
			break;
	}
	for (k = 0; k < 14; k++)
		bits_read(&b, 9);
	for (i = 0; i < variant->quota_count; i++)
	{
		struct h3_map_variant_quota *q = &variant->quotas[i];

		q->id = (unsigned long)bits_read(&b, 32);
		q->minimum = (unsigned char)bits_read(&b, 8);
		q->maximum = (unsigned char)bits_read(&b, 8);
		q->count = (unsigned char)bits_read(&b, 8);
		q->most = (unsigned char)bits_read(&b, 8);
		q->price = bits_float(&b);
	}
	if (b.overrun)
	{
		snprintf(why, (size_t)why_size, "it ends before its objects do");
		return FALSE;
	}
	return TRUE;
}

/* ---------- which variant */

static struct
{
	pthread_mutex_t lock;
	boolean chosen;
	char name[256];
	/* (what was last logged: once for each map and outcome, not for each of a level's readers) */
	char logged[512];
} h3mv = { PTHREAD_MUTEX_INITIALIZER, FALSE, "", "" };

void h3_map_variant_select(
	char const *name)
{
	pthread_mutex_lock(&h3mv.lock);
	h3mv.chosen = TRUE;
	snprintf(h3mv.name, sizeof(h3mv.name), "%s", name ? name : "");
	pthread_mutex_unlock(&h3mv.lock);
}

static void selected_get(char *out, size_t size)
{
	pthread_mutex_lock(&h3mv.lock);
	if (h3mv.chosen)
		snprintf(out, size, "%s", h3mv.name);
	else
	{
		char const *setting = getenv("HALO_H3_MAP_VARIANT");

		snprintf(out, size, "%s", setting ? setting : "");
	}
	pthread_mutex_unlock(&h3mv.lock);
}

char const *h3_map_variant_selected(void)
{
	static char name[256];

	selected_get(name, sizeof(name));
	return name;
}

static void log_once(char const *line)
{
	boolean fresh;

	pthread_mutex_lock(&h3mv.lock);
	fresh = strncmp(h3mv.logged, line, sizeof(h3mv.logged) - 1) != 0;
	if (fresh)
		snprintf(h3mv.logged, sizeof(h3mv.logged), "%s", line);
	pthread_mutex_unlock(&h3mv.lock);
	if (fresh)
		platform_log("%s", line);
}

/* (a file by its path on this machine: the folders below are made host paths first, as a path a player gives is) */
static FILE *file_open(char const *path)
{
#ifdef _WIN32
	return fopen(path, "rb");
#else
#pragma push_macro("fopen")
#undef fopen
	return fopen(path, "rb");
#pragma pop_macro("fopen")
#endif
}

static unsigned char *file_read(char const *path, unsigned long *size)
{
	FILE *file = file_open(path);
	unsigned char *data = NULL;
	long length;

	*size = 0;
	if (!file)
		return NULL;
	if (fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) > 0 && length <= 0x100000 && fseek(file, 0, SEEK_SET) == 0)
	{
		data = malloc((size_t)length);
		if (data && fread(data, 1, (size_t)length, file) != (size_t)length)
		{
			free(data);
			data = NULL;
		}
		if (data)
			*size = (unsigned long)length;
	}
	fclose(file);
	return data;
}

static boolean variant_file_read(char const *path, struct h3_map_variant *variant, char *why, long why_size)
{
	unsigned long size;
	unsigned char *data = file_read(path, &size);
	boolean read;

	if (!data)
	{
		snprintf(why, (size_t)why_size, "it is not a file this reads");
		return FALSE;
	}
	read = h3_map_variant_read(data, size, variant, why, why_size);
	free(data);
	return read;
}

static boolean name_is_variant_file(char const *name)
{
	size_t length = strlen(name);

	return length > 5 && !strcasecmp(name + length - 5, ".mvar");
}

/* (the folders map variants lie in, beside the maps folder - as the game's files have them - or in it) */
enum
{
	NUMBER_OF_VARIANT_FOLDERS = 3,
	/* the most files a folder is looked through for */
	VARIANT_FOLDER_MAXIMUM_FILES = 1024,
	VARIANT_FILE_NAME_SIZE = 96,
};

/* the folder's path on this machine, with no separator at its end */
static void folder_path(char const *maps_directory, unsigned folder, char *out, size_t size)
{
#ifdef _WIN32
	/* (the port's file calls take the game's path and find its folder themselves, xbox_files.c) */
	static char const *const folders[NUMBER_OF_VARIANT_FOLDERS] = { "..\\map_variants", "..\\hopper_map_variants", "map_variants" };
	size_t length = strlen(maps_directory);

	snprintf(out, size, "%s%s%s", maps_directory, length && maps_directory[length - 1] == '\\' ? "" : "\\", folders[folder]);
#else
	static char const *const folders[NUMBER_OF_VARIANT_FOLDERS] = { "../map_variants", "../hopper_map_variants", "map_variants" };
	char host[1024];
	size_t length;

	platform_translate_path(maps_directory, host, sizeof(host));
	length = strlen(host);
	while (length > 1 && host[length - 1] == '/')
		host[--length] = 0;
	snprintf(out, size, "%s/%s", host, folders[folder]);
#endif
}

static void file_path(char const *folder, char const *name, char *out, size_t size)
{
#ifdef _WIN32
	snprintf(out, size, "%s\\%s", folder, name);
#else
	snprintf(out, size, "%s/%s", folder, name);
#endif
}

/* the map variant files' names in a folder, in their names' order. The count (0: no such folder) */
static long folder_names(char const *folder, char (*names)[VARIANT_FILE_NAME_SIZE], long maximum)
{
	long count = 0, at;
#ifdef _WIN32
	char pattern[1100];
	WIN32_FIND_DATAA data;
	HANDLE find;

	snprintf(pattern, sizeof(pattern), "%s\\*.mvar", folder);
	if ((find = FindFirstFileA(pattern, &data)) == INVALID_HANDLE_VALUE)
		return 0;
	do
	{
		char const *name = data.cFileName;
#else
	DIR *directory = opendir(folder);
	struct dirent *entry;

	if (!directory)
		return 0;
	while ((entry = readdir(directory)) != NULL)
	{
		char const *name = entry->d_name;
#endif
		if (!name_is_variant_file(name) || strlen(name) >= VARIANT_FILE_NAME_SIZE || count >= maximum)
			continue;
		/* (in the files' names' order, whatever order the folder gives them in) */
		for (at = count; at > 0 && strcasecmp(names[at - 1], name) > 0; at--)
			memcpy(names[at], names[at - 1], VARIANT_FILE_NAME_SIZE);
		snprintf(names[at], VARIANT_FILE_NAME_SIZE, "%s", name);
		count++;
#ifdef _WIN32
	} while (FindNextFileA(find, &data));
	CloseHandle(find);
#else
	}
	closedir(directory);
#endif
	return count;
}

long h3_map_variant_list(
	char const *maps_directory,
	unsigned long map_id,
	struct h3_map_variant_name *names,
	long maximum)
{
	struct h3_map_variant *variant = malloc(sizeof(*variant));
	char (*files)[VARIANT_FILE_NAME_SIZE] = malloc(sizeof(*files) * VARIANT_FOLDER_MAXIMUM_FILES);
	long count = 0;
	unsigned f;

	if (variant && files && maps_directory)
	{
		for (f = 0; f < NUMBER_OF_VARIANT_FOLDERS && count < maximum; f++)
		{
			char folder[1100], path[1300], why[96];
			long n = folder_names((folder_path(maps_directory, f, folder, sizeof(folder)), folder), files, VARIANT_FOLDER_MAXIMUM_FILES);
			long i;

			for (i = 0; i < n && count < maximum; i++)
			{
				file_path(folder, files[i], path, sizeof(path));
				if (!variant_file_read(path, variant, why, sizeof(why)) || variant->map_id != map_id)
					continue;
				snprintf(names[count].file, sizeof(names[count].file), "%s", files[i]);
				snprintf(names[count].title, sizeof(names[count].title), "%s", variant->title);
				count++;
			}
		}
	}
	free(files);
	free(variant);
	return count;
}

/* (the selected variant found and read, if it is this map's. FALSE with why "": it is another map's,
or there is none of that name, nothing to say) */
static boolean variant_find(char const *maps_directory, char const *name, unsigned long map_id, struct h3_map_variant *variant,
	char *file, size_t file_size, char *why, long why_size)
{
	char (*files)[VARIANT_FILE_NAME_SIZE];
	unsigned f;

	why[0] = 0;
	/* a file by its path on this machine */
	if (strchr(name, '/') || strchr(name, '\\'))
	{
		snprintf(file, file_size, "%s", name);
		if (!variant_file_read(file, variant, why, why_size))
			return FALSE;
		if (variant->map_id != map_id)
		{
			why[0] = 0;
			return FALSE;
		}
		return TRUE;
	}
	if (!maps_directory)
		return FALSE;
	files = malloc(sizeof(*files) * VARIANT_FOLDER_MAXIMUM_FILES);
	if (!files)
		return FALSE;
	/* a file of that name, ".mvar" or not; else a variant of this map with that title (of several, the first by file name) */
	for (f = 0; f < NUMBER_OF_VARIANT_FOLDERS * 2; f++)
	{
		char folder[1100], wanted[VARIANT_FILE_NAME_SIZE + 8];
		long n = folder_names((folder_path(maps_directory, f % NUMBER_OF_VARIANT_FOLDERS, folder, sizeof(folder)), folder), files,
			VARIANT_FOLDER_MAXIMUM_FILES);
		long i;

		snprintf(wanted, sizeof(wanted), "%s%s", name, name_is_variant_file(name) ? "" : ".mvar");
		for (i = 0; i < n; i++)
		{
			char why_not[96];

			file_path(folder, files[i], file, file_size);
			if (f < NUMBER_OF_VARIANT_FOLDERS)
			{
				if (strcasecmp(files[i], wanted))
					continue;
				free(files);
				if (!variant_file_read(file, variant, why, why_size))
					return FALSE;
				if (variant->map_id != map_id)
				{
					why[0] = 0;
					return FALSE;
				}
				return TRUE;
			}
			if (variant_file_read(file, variant, why_not, sizeof(why_not)) && variant->map_id == map_id && !strcasecmp(variant->title, name))
			{
				free(files);
				return TRUE;
			}
		}
	}
	free(files);
	return FALSE;
}

/* ---------- over the scenario */

enum
{
	H3MV_SCNR_MAP_ID = 0xC,
	H3MV_PLACEMENT_FLAGS = 4,
	H3MV_PLACEMENT_POSITION = 8,
	H3MV_PLACEMENT_ROTATION = 0x14,
	H3MV_PLACEMENT_SCALE = 0x20,
	/* (a placement's multiplayer settings: its last bytes) */
	H3MV_MULTIPLAYER_SIZE = 0x34,
	H3MV_PALETTE_SIZE = 0x10,
	H3MV_VARIANT_PALETTE = 0x1E0,
	H3MV_VARIANT_PALETTE_SIZE = 0x1C,
	NUMBER_OF_H3MV_BLOCKS = 5,
};

/* the scenario's placements a map variant's objects are, in the variant's order */
static struct
{
	unsigned long placements, palette, size, group;
	/* (which of a quota's palettes this block's own is) */
	unsigned quota_palette;
	char const *word;
} const h3mv_blocks[NUMBER_OF_H3MV_BLOCKS] =
{
	{ 0xE4, 0xF0, 0xA8, 'vehi', 9, "vehicles" },
	{ 0x114, 0x120, 0xA8, 'weap', 10, "weapons" },
	/* (no file has a quota of palette 11: taken to be the equipment's, the one placement palette left) */
	{ 0xFC, 0x108, 0x8C, 'eqip', 11, "equipment" },
	{ 0xB4, 0xC0, 0xB4, 'scen', 8, "scenery" },
	{ 0x5BC, 0x5C8, 0xB0, 'bloc', 12, "crates" },
};

struct block_copy
{
	unsigned char *elements;
	long count, room;
	unsigned char *palette;
	long palette_count, palette_room;
	boolean changed, palette_changed;
};

static void put16(unsigned char *p, unsigned value)
{
	p[0] = (unsigned char)value; p[1] = (unsigned char)(value >> 8);
}

static void put32(unsigned char *p, unsigned long value)
{
	p[0] = (unsigned char)value; p[1] = (unsigned char)(value >> 8); p[2] = (unsigned char)(value >> 16); p[3] = (unsigned char)(value >> 24);
}

static void putf(unsigned char *p, float value)
{
	unsigned int word;

	memcpy(&word, &value, sizeof(word));
	put32(p, word);
}

static unsigned long get32(unsigned char const *p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

/* (a quota's object: the tag, or NONE) */
static long quota_tag(struct h3_cache *cache, unsigned long scenario, struct h3_map_variant const *variant, long quota)
{
	unsigned long id, block;
	unsigned palette, index, b;
	long count;

	if (quota < 0 || quota >= variant->quota_count)
		return NONE;
	id = variant->quotas[quota].id;
	palette = (unsigned)(id >> 16);
	index = (unsigned)(id & 0xFFFF);
	if (palette >= 1 && palette <= 7)
	{
		if (!h3_cache_block(cache, scenario + H3MV_VARIANT_PALETTE + 0xC * (palette - 1), H3MV_VARIANT_PALETTE_SIZE, &count, &block) ||
			(long)index >= count)
		{
			return NONE;
		}
		return h3_cache_reference(cache, block + H3MV_VARIANT_PALETTE_SIZE * (unsigned long)index);
	}
	for (b = 0; b < NUMBER_OF_H3MV_BLOCKS; b++)
	{
		if (h3mv_blocks[b].quota_palette != palette)
			continue;
		if (!h3_cache_block(cache, scenario + h3mv_blocks[b].palette, H3MV_PALETTE_SIZE, &count, &block) || (long)index >= count)
			return NONE;
		return h3_cache_reference(cache, block + H3MV_PALETTE_SIZE * (unsigned long)index);
	}
	return NONE;
}

/* (an object's place and multiplayer settings written into a placement) */
static void placement_write(unsigned char *element, unsigned long size, struct h3_map_variant_object const *o)
{
	unsigned char *mp = element + size - H3MV_MULTIPLAYER_SIZE;
	float const *f = o->forward, *u = o->up;
	/* (the level builder's turn of a placement: its yaw about z, then its pitch about y - nose up for a
	negative one - and its roll about x. Its up's x is the pitch's sine alone) */
	float pitch_turn = asinf(u[0] > 1.0f ? 1.0f : u[0] < -1.0f ? -1.0f : u[0]);
	float roll = atan2f(-u[1], u[2]);
	float y = f[1] * cosf(roll) + f[2] * sinf(roll);
	float z = -f[1] * sinf(roll) + f[2] * cosf(roll);
	float yaw = atan2f(y, f[0] * cosf(pitch_turn) - z * sinf(pitch_turn));
	boolean symmetric = (o->mp_flags & 0x04) != 0, asymmetric = (o->mp_flags & 0x08) != 0;
	int k;

	for (k = 0; k < 3; k++)
		putf(element + H3MV_PLACEMENT_POSITION + 4 * k, o->position[k]);
	putf(element + H3MV_PLACEMENT_ROTATION, yaw);
	putf(element + H3MV_PLACEMENT_ROTATION + 4, -pitch_turn);
	putf(element + H3MV_PLACEMENT_ROTATION + 8, roll);
	mp[0] = symmetric && !asymmetric ? 1 : asymmetric && !symmetric ? 2 : 0;
	put16(mp + 4, o->engines);
	put16(mp + 6, o->team);
	/* (the shared number: a teleporter's is its channel, kept apart from the others' in a placement.
	A stand-in rule: the files' scenario teleporters were none of them left where they were to check it) */
	if (o->type >= 9 && o->type <= 11)
		mp[0x12] = o->shared;
	else
		mp[8] = o->shared;
	put16(mp + 0xC, o->spawn_seconds);
	mp[0x11] = o->shape;
	if (o->shape)
	{
		putf(mp + 0x20, o->width);
		putf(mp + 0x24, o->length);
		putf(mp + 0x28, o->top);
		putf(mp + 0x2C, o->bottom);
	}
}

void h3_map_variant_cache_opened(
	struct h3_cache *cache,
	char const *maps_directory)
{
	char name[256], file[900], why[160], line[512];
	char const *path;
	struct h3_cache_tag scenario_tag;
	unsigned long scenario, map_id;
	struct h3_map_variant *variant = NULL;
	struct block_copy blocks[NUMBER_OF_H3MV_BLOCKS];
	long slot_block[H3_MAP_VARIANT_MAXIMUM_OBJECTS], slot_index[H3_MAP_VARIANT_MAXIMUM_OBJECTS];
	long total = 0, moved = 0, removed = 0, added = 0, skipped = 0, i;
	unsigned b;
	boolean ok = TRUE;

	selected_get(name, sizeof(name));
	if (!name[0] || !cache)
		return;
	path = h3_cache_scenario_path(cache);
	/* (multiplayer maps alone have variants) */
	if (!path || (!strstr(path, "\\multi\\") && !strstr(path, "\\dlc\\")))
		return;
	if (!h3_cache_tag_get(cache, h3_cache_find_tag(cache, 'scnr', path), &scenario_tag) || !scenario_tag.address)
		return;
	scenario = scenario_tag.address;
	map_id = h3_cache_read32(cache, scenario + H3MV_SCNR_MAP_ID);
	variant = malloc(sizeof(*variant));
	if (!variant)
		return;
	memset(blocks, 0, sizeof(blocks));
	if (!variant_find(maps_directory, name, map_id, variant, file, sizeof(file), why, sizeof(why)))
	{
		if (why[0])
		{
			snprintf(line, sizeof(line), "h3 map variant: %s: \"%s\" is not read: %s: the map as it is", h3_cache_name(cache), name, why);
			log_once(line);
		}
		else
		{
			snprintf(line, sizeof(line), "h3 map variant: %s: \"%s\" is no map variant of this map (its id %lu) in the map variant "
				"folders: the map as it is", h3_cache_name(cache), name, map_id);
			log_once(line);
		}
		free(variant);
		return;
	}
	why[0] = 0;
	/* the scenario's placements, with room for the variant's own objects */
	for (b = 0; b < NUMBER_OF_H3MV_BLOCKS && ok; b++)
	{
		struct block_copy *copy = &blocks[b];
		unsigned long elements, palette;
		unsigned long size = h3mv_blocks[b].size;

		if (!h3_cache_block(cache, scenario + h3mv_blocks[b].placements, size, &copy->count, &elements) ||
			!h3_cache_block(cache, scenario + h3mv_blocks[b].palette, H3MV_PALETTE_SIZE, &copy->palette_count, &palette) ||
			copy->count > 0x4000 || copy->palette_count > 0x4000)
		{
			snprintf(why, sizeof(why), "the scenario's %s are not read", h3mv_blocks[b].word);
			ok = FALSE;
			break;
		}
		copy->room = copy->count + variant->object_count;
		copy->palette_room = copy->palette_count + variant->object_count;
		copy->elements = calloc((size_t)copy->room, size);
		copy->palette = calloc((size_t)copy->palette_room, H3MV_PALETTE_SIZE);
		if (!copy->elements || !copy->palette ||
			(copy->count && !h3_cache_read(cache, elements, (unsigned long)copy->count * size, copy->elements)) ||
			(copy->palette_count && !h3_cache_read(cache, palette, (unsigned long)copy->palette_count * H3MV_PALETTE_SIZE, copy->palette)))
		{
			snprintf(why, sizeof(why), "the scenario's %s are not read", h3mv_blocks[b].word);
			ok = FALSE;
			break;
		}
		for (i = 0; i < copy->count && total < H3_MAP_VARIANT_MAXIMUM_OBJECTS; i++, total++)
		{
			slot_block[total] = (long)b;
			slot_index[total] = i;
		}
	}
	if (ok && total != variant->scenario_count)
	{
		snprintf(why, sizeof(why), "it has %ld of the scenario's objects and this map has %ld: saved on another version of the map",
			variant->scenario_count, total);
		ok = FALSE;
	}
	/* each of the scenario's objects the variant names is the kind the map places there */
	for (i = 0; ok && i < variant->scenario_count; i++)
	{
		struct h3_map_variant_object const *o = &variant->objects[i];
		struct block_copy const *copy = &blocks[slot_block[i]];
		unsigned char const *element = copy->elements + h3mv_blocks[slot_block[i]].size * (unsigned long)slot_index[i];
		short index = (short)(element[0] | (element[1] << 8));
		long tag;

		if (!o->exists || o->quota < 0)
			continue;
		tag = quota_tag(cache, scenario, variant, o->quota);
		if (tag == NONE || index < 0 || index >= copy->palette_count ||
			(get32(copy->palette + H3MV_PALETTE_SIZE * (unsigned long)index + 0xC) & 0xFFFF) != (unsigned long)(tag & 0xFFFF))
		{
			snprintf(why, sizeof(why), "its object %ld is not what this map places there: saved on another version of the map", i);
			ok = FALSE;
		}
	}
	for (i = 0; ok && i < variant->object_count; i++)
	{
		struct h3_map_variant_object const *o = &variant->objects[i];

		if (!o->exists)
			continue;
		if (i < variant->scenario_count)
		{
			struct block_copy *copy = &blocks[slot_block[i]];
			unsigned long size = h3mv_blocks[slot_block[i]].size;
			unsigned char *element = copy->elements + size * (unsigned long)slot_index[i];

			if (o->flags & 0x20)
			{
				/* (removed: the placement's "not placed" flag, as the builder reads it) */
				put32(element + H3MV_PLACEMENT_FLAGS, get32(element + H3MV_PLACEMENT_FLAGS) | 1);
				copy->changed = TRUE;
				removed++;
			}
			else if (o->placed && (o->flags & 0x02))
			{
				placement_write(element, size, o);
				copy->changed = TRUE;
				moved++;
			}
			continue;
		}
		if (!(o->flags & 0x01) || (o->flags & 0x20) || !o->placed)
			continue;
		{
			long tag = quota_tag(cache, scenario, variant, o->quota);
			struct h3_cache_tag t;
			struct block_copy *copy;
			unsigned long size;
			unsigned char *element;
			long index, template = NONE, k;

			if (tag == NONE || !h3_cache_tag_get(cache, tag, &t))
			{
				skipped++;
				continue;
			}
			for (b = 0; b < NUMBER_OF_H3MV_BLOCKS && h3mv_blocks[b].group != t.group_tag; b++)
				;
			if (b >= NUMBER_OF_H3MV_BLOCKS)
			{
				/* (an object of a kind the builder places from none of these blocks) */
				skipped++;
				continue;
			}
			copy = &blocks[b];
			size = h3mv_blocks[b].size;
			if (copy->count >= copy->room)
			{
				skipped++;
				continue;
			}
			/* its kind in the block's palette, added to it if the map places none */
			for (index = 0; index < copy->palette_count &&
				(get32(copy->palette + H3MV_PALETTE_SIZE * (unsigned long)index + 0xC) & 0xFFFF) != (unsigned long)(tag & 0xFFFF); index++)
				;
			if (index >= copy->palette_count)
			{
				unsigned char entry[H3MV_PALETTE_SIZE];
				unsigned long id = variant->quotas[o->quota].id, block;
				long count;
				boolean have = FALSE;

				/* (the tag reference as the quota's palette holds it) */
				if ((id >> 16) >= 1 && (id >> 16) <= 7)
				{
					have = h3_cache_block(cache, scenario + H3MV_VARIANT_PALETTE + 0xC * ((id >> 16) - 1), H3MV_VARIANT_PALETTE_SIZE, &count, &block) &&
						(long)(id & 0xFFFF) < count &&
						h3_cache_read(cache, block + H3MV_VARIANT_PALETTE_SIZE * (id & 0xFFFF), H3MV_PALETTE_SIZE, entry);
				}
				if (!have || copy->palette_count >= copy->palette_room || copy->palette_count >= 0x7FFF)
				{
					skipped++;
					continue;
				}
				memcpy(copy->palette + H3MV_PALETTE_SIZE * (unsigned long)copy->palette_count, entry, H3MV_PALETTE_SIZE);
				index = copy->palette_count++;
				copy->palette_changed = TRUE;
			}
			/* a placement like the map's own of the kind (or, with none, its first of any; a stand-in for
			the fields this does not read: with no placement at all, zeros) */
			for (k = 0; k < copy->count; k++)
			{
				unsigned char const *e = copy->elements + size * (unsigned long)k;

				if ((short)(e[0] | (e[1] << 8)) == (short)index)
				{
					template = k;
					break;
				}
			}
			if (template == NONE && copy->count > 0)
				template = 0;
			element = copy->elements + size * (unsigned long)copy->count;
			if (template != NONE)
				memcpy(element, copy->elements + size * (unsigned long)template, size);
			else
				memset(element, 0, size);
			put16(element, (unsigned)index);
			put16(element + 2, 0xFFFF);
			put32(element + H3MV_PLACEMENT_FLAGS, 0);
			putf(element + H3MV_PLACEMENT_SCALE, 0.0f);
			memset(element + size - H3MV_MULTIPLAYER_SIZE, 0, H3MV_MULTIPLAYER_SIZE);
			put16(element + size - H3MV_MULTIPLAYER_SIZE + 0x16, 0xFFFF);
			placement_write(element, size, o);
			copy->count++;
			copy->changed = TRUE;
			added++;
		}
	}
	for (b = 0; ok && b < NUMBER_OF_H3MV_BLOCKS; b++)
	{
		struct block_copy *copy = &blocks[b];

		if (copy->palette_changed &&
			!h3_cache_overlay_block(cache, scenario + h3mv_blocks[b].palette, H3MV_PALETTE_SIZE, copy->palette_count, copy->palette))
		{
			snprintf(why, sizeof(why), "no room for its %s", h3mv_blocks[b].word);
			ok = FALSE;
		}
		if (ok && copy->changed &&
			!h3_cache_overlay_block(cache, scenario + h3mv_blocks[b].placements, h3mv_blocks[b].size, copy->count, copy->elements))
		{
			snprintf(why, sizeof(why), "no room for its %s", h3mv_blocks[b].word);
			ok = FALSE;
		}
	}
	{
		char const *leaf = strrchr(file, '/');

		leaf = leaf ? leaf + 1 : file;
		if (ok)
		{
			snprintf(line, sizeof(line), "h3 map variant: %s: \"%s\" (%s) laid over the scenario: of its %ld objects, %ld of the map's "
				"moved or changed, %ld removed, %ld added, %ld of kinds not placed", h3_cache_name(cache), variant->title, leaf,
				variant->object_count, moved, removed, added, skipped);
		}
		else
		{
			snprintf(line, sizeof(line), "h3 map variant: %s: \"%s\" (%s) is not used: %s: the map as it is", h3_cache_name(cache),
				variant->title, leaf, why);
		}
		log_once(line);
	}
	for (b = 0; b < NUMBER_OF_H3MV_BLOCKS; b++)
	{
		free(blocks[b].elements);
		free(blocks[b].palette);
	}
	free(variant);
}
