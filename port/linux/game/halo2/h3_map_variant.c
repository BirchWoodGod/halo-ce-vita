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

A variant is written back the same way (h3_map_variant_write): the header chunk ('_blf', its byte order mark and
"map variant"), the author chunk ('athr', as the files' own read), the 'mvar' chunk and the end chunk ('_eof', its own
place). Every field read is kept, so a file read and written again is the same bytes; the Collection's '_fsm' chunk
after the end is not written. Forge's save (h3_map_variant_save) makes one from the variant the map was played on, or
the map's default variant with its changes taken off, and the editor's changes.

The Xbox 360's own map variant files (a player's Forge maps, h3_saved_files.h) are read as well: the variant object
as the 360 keeps it in memory, its places as floats, its quotas' objects as the tags of the map file it was saved on.
Those are made this map's palettes' as the variant is laid over a map: by the tags, when the variant's checksum is
this map file's (the CRC-32 of the signature in its header: the same Xbox 360 map); otherwise - an MCC copy of the
map, or another 360 one - by the order the original makes a variant's quotas in (the map's sandbox palettes, in
turn: vehicles, weapons, equipment, scenery, teleporters, goals, spawners), each quota checked against the palette
entry it falls on (its most allowed and its price), and logged. A variant whose quotas don't fit the map is not used.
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
#include <time.h>

#include "h3_map_variant.h"
#include "h3_cache.h"
#include "h3_saved_files.h"
#include "../halo3/h3_placement_rules.h"
#include "../../src/port_folders.h"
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
const char *platform_folder(enum port_folder folder);
static boolean h3_map_variant_read_x360(unsigned char const *data, unsigned long size, struct h3_map_variant *variant, char *why,
	long why_size);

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
	/* (an Xbox 360 file: its own reader) */
	if (size >= 0x30 && (!memcmp(data, "_blf", 4) || !memcmp(data, "flb_", 4)))
	{
		struct h3sf_blf blf;

		if (h3sf_blf_read(data, size, &blf, NULL, 0) && h3sf_blf_chunk(&blf, "mapv", -1))
			return h3_map_variant_read_x360(data, size, variant, why, why_size);
	}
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
	{
		struct h3_map_variant_header *h = &variant->header;

		h->id = bits_read(&b, 64);
		for (i = 0, k = 0; i < 16; i++)
		{
			unsigned c = (unsigned)bits_read(&b, 16);

			if (!c)
				break;
			h->title[i] = (unsigned short)c;
			/* (the title as plain text: what a list shows and a name is matched to) */
			variant->title[k++] = c >= 0x20 && c < 0x7F ? (char)c : '?';
		}
		variant->title[k] = 0;
		for (i = 0; i < 128; i++)
		{
			unsigned c = (unsigned)bits_read(&b, 8);

			if (!c)
				break;
			h->description[i] = (char)c;
		}
		for (i = 0, k = 0; i < 16; i++)
		{
			unsigned c = (unsigned)bits_read(&b, 8);

			if (!c)
				break;
			h->author[i] = (char)c;
			variant->author[k++] = c >= 0x20 && c < 0x7F ? (char)c : '?';
		}
		variant->author[k] = 0;
		h->file_type = (unsigned char)bits_read(&b, 5);
		h->flag = (unsigned char)bits_read(&b, 1);
		h->owner = bits_read(&b, 64);
		h->size = bits_read(&b, 64);
		h->date = bits_read(&b, 64);
		h->length = (unsigned long)bits_read(&b, 32);
		h->campaign = (unsigned long)bits_read(&b, 32);
		bits_read(&b, 32); /* (the map's id, again below) */
		h->engine = (unsigned char)bits_read(&b, 4);
		h->difficulty = (unsigned char)bits_read(&b, 3);
		h->hopper = (unsigned short)bits_read(&b, 16);
		h->game = bits_read(&b, 64);
	}
	k = (int)bits_read(&b, 8);
	if (b.overrun || k != H3_MAP_VARIANT_VERSION)
	{
		snprintf(why, (size_t)why_size, "its version is %d, not %d", k, H3_MAP_VARIANT_VERSION);
		return FALSE;
	}
	variant->header.version = (unsigned char)k;
	variant->header.checksum = (unsigned long)bits_read(&b, 32);
	variant->scenario_count = (long)bits_read(&b, 10);
	variant->object_count = (long)bits_read(&b, 10);
	variant->quota_count = (long)bits_read(&b, 9);
	variant->map_id = (unsigned long)bits_read(&b, 32);
	variant->header.built_in = (unsigned char)bits_read(&b, 1);
	for (k = 0; k < 6; k++)
		variant->bounds[k] = bits_float(&b);
	variant->header.kind = (unsigned char)bits_read(&b, 4);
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
		o->has_parent = bits_read(&b, 1) != 0;
		if (o->has_parent)
			o->parent = bits_read(&b, 64);
		if (bits_read(&b, 1))
		{
			boolean up_default;
			unsigned long up_code = 0;
			unsigned turn;
			unsigned sizes[4] = { 0, 0, 0, 0 };

			o->placed = TRUE;
			for (k = 0; k < 3; k++)
			{
				float part = (float)(o->cell[k] = (unsigned short)bits_read(&b, 16)) / 65535.0f;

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
			o->up_default = up_default;
			o->up_code = up_code;
			o->turn = (unsigned char)turn;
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
				o->sizes[k] = (unsigned short)(sizes[k] = (unsigned)bits_read(&b, 16));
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
		variant->header.starts[k] = (unsigned short)bits_read(&b, 9);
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

/* ---------- writing one */

struct bits_out
{
	unsigned char *data;
	unsigned long long at, end;
	boolean overrun;
};

static void bits_write(struct bits_out *b, unsigned long long value, int count)
{
	if (b->overrun || b->at + (unsigned)count > b->end)
	{
		b->overrun = TRUE;
		return;
	}
	while (count-- > 0)
	{
		unsigned bit = (unsigned)((value >> count) & 1);
		unsigned char *byte = &b->data[b->at >> 3];
		unsigned shift = 7 - (unsigned)(b->at & 7);

		*byte = (unsigned char)((*byte & ~(1u << shift)) | (bit << shift));
		b->at++;
	}
}

static void bits_write_float(struct bits_out *b, float value)
{
	unsigned int word;

	memcpy(&word, &value, sizeof(word));
	bits_write(b, word, 32);
}

static void file_put_be32(unsigned char *p, unsigned long value)
{
	p[0] = (unsigned char)(value >> 24); p[1] = (unsigned char)(value >> 16); p[2] = (unsigned char)(value >> 8); p[3] = (unsigned char)value;
}

/* (a chunk's name, size and version, as the files' are) */
static void chunk_head(unsigned char *p, char const *name, unsigned long size, unsigned major, unsigned minor)
{
	memcpy(p, name, 4);
	file_put_be32(p + 4, size);
	p[8] = (unsigned char)(major >> 8); p[9] = (unsigned char)major;
	p[10] = (unsigned char)(minor >> 8); p[11] = (unsigned char)minor;
}

enum
{
	/* (the files' header chunk - its byte order mark and "map variant" - and author chunk - zeros, two -1
	words and "untracked version" -, written as every file of the game's has them) */
	MVAR_BLF_SIZE = 0x30,
	MVAR_ATHR_SIZE = 0x50,
	MVAR_EOF_SIZE = 0x11,
	MVAR_CHUNK_MAJOR = 12,
	MVAR_CHUNK_MINOR = 1,
};

unsigned long h3_map_variant_write(
	struct h3_map_variant const *variant,
	unsigned char *out,
	unsigned long room)
{
	struct h3_map_variant_header const *h = &variant->header;
	struct bits_out b;
	unsigned long body, mvar_size, eof_at, i;
	int k;

	if (room < MVAR_BLF_SIZE + MVAR_ATHR_SIZE + 12 + MVAR_EOF_SIZE || variant->object_count > H3_MAP_VARIANT_MAXIMUM_OBJECTS ||
		variant->quota_count > H3_MAP_VARIANT_MAXIMUM_QUOTAS || variant->scenario_count > variant->object_count)
	{
		return 0;
	}
	memset(out, 0, room);
	chunk_head(out, "_blf", MVAR_BLF_SIZE, 1, 2);
	out[12] = 0xFF; out[13] = 0xFE;
	memcpy(out + 14, "map variant", 11);
	chunk_head(out + MVAR_BLF_SIZE, "athr", MVAR_ATHR_SIZE, 3, 1);
	memset(out + MVAR_BLF_SIZE + 0x1C, 0xFF, 8);
	memcpy(out + MVAR_BLF_SIZE + 0x24, "untracked version", 17);
	body = MVAR_BLF_SIZE + MVAR_ATHR_SIZE;
	b.data = out + body + 12;
	b.at = 0;
	b.end = (unsigned long long)(room - body - 12 - MVAR_EOF_SIZE) * 8;
	b.overrun = FALSE;
	bits_write(&b, h->id, 64);
	for (k = 0; k < 16 && h->title[k]; k++)
		bits_write(&b, h->title[k], 16);
	if (k < 16)
		bits_write(&b, 0, 16);
	for (k = 0; k < 128 && h->description[k]; k++)
		bits_write(&b, (unsigned char)h->description[k], 8);
	if (k < 128)
		bits_write(&b, 0, 8);
	for (k = 0; k < 16 && h->author[k]; k++)
		bits_write(&b, (unsigned char)h->author[k], 8);
	if (k < 16)
		bits_write(&b, 0, 8);
	bits_write(&b, h->file_type, 5);
	bits_write(&b, h->flag, 1);
	bits_write(&b, h->owner, 64);
	bits_write(&b, h->size, 64);
	bits_write(&b, h->date, 64);
	bits_write(&b, h->length, 32);
	bits_write(&b, h->campaign, 32);
	bits_write(&b, variant->map_id, 32);
	bits_write(&b, h->engine, 4);
	bits_write(&b, h->difficulty, 3);
	bits_write(&b, h->hopper, 16);
	bits_write(&b, h->game, 64);
	bits_write(&b, h->version ? h->version : H3_MAP_VARIANT_VERSION, 8);
	bits_write(&b, h->checksum, 32);
	bits_write(&b, (unsigned long long)variant->scenario_count, 10);
	bits_write(&b, (unsigned long long)variant->object_count, 10);
	bits_write(&b, (unsigned long long)variant->quota_count, 9);
	bits_write(&b, variant->map_id, 32);
	bits_write(&b, h->built_in, 1);
	for (k = 0; k < 6; k++)
		bits_write_float(&b, variant->bounds[k]);
	bits_write(&b, h->kind, 4);
	bits_write_float(&b, variant->budget);
	bits_write_float(&b, variant->spent);
	for (i = 0; i < (unsigned long)variant->object_count; i++)
	{
		struct h3_map_variant_object const *o = &variant->objects[i];

		bits_write(&b, o->exists ? 1 : 0, 1);
		if (!o->exists)
			continue;
		bits_write(&b, o->flags, 16);
		bits_write(&b, (unsigned long)o->quota & 0xFFFFFFFFUL, 32);
		bits_write(&b, o->has_parent ? 1 : 0, 1);
		if (o->has_parent)
			bits_write(&b, o->parent, 64);
		bits_write(&b, o->placed ? 1 : 0, 1);
		if (!o->placed)
			continue;
		for (k = 0; k < 3; k++)
			bits_write(&b, o->cell[k], 16);
		bits_write(&b, o->up_default ? 1 : 0, 1);
		if (!o->up_default)
			bits_write(&b, o->up_code, 19);
		bits_write(&b, o->turn, 8);
		bits_write(&b, o->type, 8);
		bits_write(&b, o->mp_flags, 8);
		bits_write(&b, o->engines, 16);
		bits_write(&b, o->shared, 8);
		bits_write(&b, o->spawn_seconds, 8);
		bits_write(&b, o->team, 8);
		bits_write(&b, o->shape, 8);
		for (k = 0; k < (o->shape == 1 ? 1 : o->shape == 2 ? 3 : o->shape == 3 ? 4 : 0); k++)
			bits_write(&b, o->sizes[k], 16);
	}
	for (k = 0; k < 14; k++)
		bits_write(&b, h->starts[k], 9);
	for (i = 0; i < (unsigned long)variant->quota_count; i++)
	{
		struct h3_map_variant_quota const *q = &variant->quotas[i];

		bits_write(&b, q->id, 32);
		bits_write(&b, q->minimum, 8);
		bits_write(&b, q->maximum, 8);
		bits_write(&b, q->count, 8);
		bits_write(&b, q->most, 8);
		bits_write_float(&b, q->price);
	}
	if (b.overrun)
		return 0;
	mvar_size = 12 + (unsigned long)((b.at + 7) / 8);
	chunk_head(out + body, "mvar", mvar_size, MVAR_CHUNK_MAJOR, MVAR_CHUNK_MINOR);
	eof_at = body + mvar_size;
	chunk_head(out + eof_at, "_eof", MVAR_EOF_SIZE, 1, 1);
	file_put_be32(out + eof_at + 12, eof_at);
	out[eof_at + 16] = 0;
	return eof_at + MVAR_EOF_SIZE;
}

/* (the axes made a cube face's up and a turn: axes_read's numbers) */
void h3_map_variant_object_place(
	struct h3_map_variant const *variant,
	struct h3_map_variant_object *object,
	float const *position,
	float const *forward,
	float const *up)
{
	float u[3] = { up[0], up[1], up[2] }, reference[3], side[3], decoded_forward[3], decoded_up[3];
	int k;

	normalize3(u);
	for (k = 0; k < 3; k++)
	{
		float low = variant->bounds[2 * k], range = variant->bounds[2 * k + 1] - low;
		float part = range > 0.0f ? (position[k] - low) / range : 0.0f;
		long cell = (long)floorf(part * 65535.0f + 0.5f);

		object->cell[k] = (unsigned short)(cell < 0 ? 0 : cell > 65535 ? 65535 : cell);
		object->position[k] = low + range * (float)object->cell[k] / 65535.0f;
	}
	object->placed = TRUE;
	object->up_default = u[2] > 0.99999f;
	object->up_code = 0;
	if (!object->up_default)
	{
		int major = fabsf(u[0]) >= fabsf(u[1]) && fabsf(u[0]) >= fabsf(u[2]) ? 0 : fabsf(u[1]) >= fabsf(u[2]) ? 1 : 2;
		int low = major == 0 ? 1 : 0, high = major == 2 ? 1 : 2;
		float scale = fabsf(u[major]) > 0.000001f ? 1.0f / fabsf(u[major]) : 0.0f;
		long a = (long)floorf((u[high] * scale + 1.0f) * 127.5f + 0.5f), c = (long)floorf((u[low] * scale + 1.0f) * 127.5f + 0.5f);
		unsigned face = (unsigned)major + (u[major] < 0.0f ? 3u : 0u);

		a = a < 0 ? 0 : a > 255 ? 255 : a;
		c = c < 0 ? 0 : c > 255 ? 255 : c;
		object->up_code = ((unsigned long)a << 11) | ((unsigned long)c << 3) | face;
	}
	/* (the turn about the up as it reads back: from the decoded up's reference axis) */
	axes_read(object->up_default, object->up_code, 128, decoded_forward, decoded_up);
	if (fabsf(decoded_up[0]) >= fabsf(decoded_up[1]))
	{
		reference[0] = decoded_up[2]; reference[1] = 0.0f; reference[2] = -decoded_up[0];
	}
	else
	{
		reference[0] = 0.0f; reference[1] = decoded_up[2]; reference[2] = -decoded_up[1];
	}
	normalize3(reference);
	side[0] = decoded_up[1] * reference[2] - decoded_up[2] * reference[1];
	side[1] = decoded_up[2] * reference[0] - decoded_up[0] * reference[2];
	side[2] = decoded_up[0] * reference[1] - decoded_up[1] * reference[0];
	{
		float angle = atan2f(forward[0] * side[0] + forward[1] * side[1] + forward[2] * side[2],
			forward[0] * reference[0] + forward[1] * reference[1] + forward[2] * reference[2]);
		long turn = (long)floorf((angle + 3.14159265359f) / 6.28318530718f * 255.0f + 0.5f);

		/* (-pi and pi are one way: the files write 0 for it, never 255) */
		object->turn = (unsigned char)(turn <= 0 || turn >= 255 ? 0 : turn);
	}
	axes_read(object->up_default, object->up_code, object->turn, object->forward, object->up);
}

void h3_map_variant_object_shape(
	struct h3_map_variant_object *object,
	unsigned char shape,
	float width,
	float length,
	float top,
	float bottom)
{
	float sizes[4];
	int k, count = shape == 1 ? 1 : shape == 2 ? 3 : shape == 3 ? 4 : 0;

	object->shape = shape <= 3 ? shape : 0;
	sizes[0] = width;
	sizes[1] = shape == 2 ? top : length;
	sizes[2] = shape == 2 ? bottom : top;
	sizes[3] = bottom;
	memset(object->sizes, 0, sizeof(object->sizes));
	for (k = 0; k < count; k++)
	{
		long value = (long)floorf(sizes[k] * 65535.0f / 60.0f + 0.5f);

		object->sizes[k] = (unsigned short)(value < 0 ? 0 : value > 65535 ? 65535 : value);
	}
	object->width = (float)object->sizes[0] * 60.0f / 65535.0f;
	object->length = shape == 3 ? (float)object->sizes[1] * 60.0f / 65535.0f : 0.0f;
	object->top = shape == 2 ? (float)object->sizes[1] * 60.0f / 65535.0f : shape == 3 ? (float)object->sizes[2] * 60.0f / 65535.0f : 0.0f;
	object->bottom = shape == 2 ? (float)object->sizes[2] * 60.0f / 65535.0f : shape == 3 ? (float)object->sizes[3] * 60.0f / 65535.0f : 0.0f;
}

/* ---------- an Xbox 360 file */

/* (a 360 file's object made this reader's: the file's floats kept, the packed numbers a written file would have made
from them) */
static void x360_object(struct h3_map_variant const *variant, struct h3sf_map_variant_object const *in, long index,
	struct h3_map_variant_object *o)
{
	struct h3_map_variant_object packed;
	int k;

	memset(o, 0, sizeof(*o));
	if (!in->flags)
		return;
	o->exists = TRUE;
	o->flags = in->flags;
	o->quota = in->quota;
	o->has_parent = (in->flags & 0x100) != 0;
	if (o->has_parent)
	{
		o->parent = ((unsigned long long)in->parent_id << 32) | ((unsigned long long)(unsigned short)in->parent_bsp << 16) |
			((unsigned long long)(unsigned char)in->parent_type << 8) | (unsigned char)in->parent_source;
	}
	/* (what the original packs a place for: an edited object, or one the variant added) */
	if (!(in->flags & 0x02) && index < variant->scenario_count)
		return;
	packed = *o;
	h3_map_variant_object_place(variant, &packed, in->position, in->forward, in->up);
	o->placed = TRUE;
	memcpy(o->cell, packed.cell, sizeof(o->cell));
	o->up_default = packed.up_default;
	o->up_code = packed.up_code;
	o->turn = packed.turn;
	for (k = 0; k < 3; k++)
	{
		o->position[k] = in->position[k];
		o->forward[k] = in->forward[k];
		o->up[k] = in->up[k];
	}
	o->type = in->type;
	o->mp_flags = in->placement_flags;
	o->engines = in->engine_flags;
	o->shared = in->shared;
	o->spawn_seconds = in->spawn_seconds;
	o->team = in->team;
	packed = *o;
	h3_map_variant_object_shape(&packed, in->shape, in->width, in->length, in->top, in->bottom);
	o->shape = packed.shape;
	memcpy(o->sizes, packed.sizes, sizeof(o->sizes));
	o->width = o->shape ? in->width : 0.0f;
	o->length = o->shape == 3 ? in->length : 0.0f;
	o->top = o->shape >= 2 ? in->top : 0.0f;
	o->bottom = o->shape >= 2 ? in->bottom : 0.0f;
}

static void x360_from_file(struct h3sf_map_variant const *file, struct h3_map_variant *variant)
{
	struct h3_map_variant_header *h = &variant->header;
	struct h3sf_metadata const *m = &file->metadata;
	long i;
	int k;

	memset(variant, 0, sizeof(*variant));
	variant->x360 = TRUE;
	h->id = m->unique_id;
	for (k = 0; k < 16 && m->name[k]; k++)
		h->title[k] = m->name[k];
	h3sf_name_text(m->name, variant->title, sizeof(variant->title));
	memcpy(h->description, m->description, sizeof(m->description));
	h->description[sizeof(h->description) - 1] = 0;
	memcpy(h->author, m->author, sizeof(m->author));
	h->author[sizeof(h->author) - 1] = 0;
	for (k = 0; k < (int)sizeof(variant->author) - 1 && h->author[k]; k++)
		variant->author[k] = h->author[k] >= 0x20 && h->author[k] < 0x7F ? h->author[k] : '?';
	variant->author[k] = 0;
	h->file_type = (unsigned char)(m->file_type & 0x1F);
	h->flag = m->author_is_online ? 1 : 0;
	h->owner = m->author_id;
	h->size = m->size_in_bytes;
	h->date = m->date;
	h->length = (unsigned long)m->length_seconds;
	h->campaign = (unsigned long)m->campaign_id;
	h->engine = (unsigned char)(m->game_engine_type & 0xF);
	h->difficulty = (unsigned char)(m->campaign_difficulty & 0x7);
	h->hopper = m->campaign_insertion_point;
	h->game = m->game_id;
	/* (the version this reader's own form has: a variant written back is the Collection's form) */
	h->version = H3_MAP_VARIANT_VERSION;
	h->checksum = file->map_signature_hash;
	h->built_in = file->built_in;
	h->kind = (unsigned char)(file->engine_subtype & 0xF);
	for (k = 0; k < 14; k++)
		h->starts[k] = (unsigned short)((file->type_start[k] + 1) & 0x1FF);
	variant->map_id = (unsigned long)file->map_id;
	variant->scenario_count = file->scenario_objects;
	variant->object_count = file->variant_objects;
	variant->quota_count = file->quota_count;
	memcpy(variant->bounds, file->bounds, sizeof(variant->bounds));
	variant->budget = file->budget;
	variant->spent = file->spent;
	for (i = 0; i < variant->object_count; i++)
		x360_object(variant, &file->objects[i], i, &variant->objects[i]);
	for (i = 0; i < variant->quota_count; i++)
	{
		struct h3_map_variant_quota *q = &variant->quotas[i];

		q->id = file->quotas[i].definition;
		q->minimum = file->quotas[i].minimum;
		q->maximum = file->quotas[i].maximum;
		q->count = file->quotas[i].placed;
		q->most = file->quotas[i].maximum_allowed;
		q->price = file->quotas[i].price;
	}
}

static boolean h3_map_variant_read_x360(unsigned char const *data, unsigned long size, struct h3_map_variant *variant, char *why,
	long why_size)
{
	struct h3sf_map_variant *file = malloc(sizeof(*file));
	struct h3sf_blf blf;
	char reason[H3SF_WHY_SIZE];
	boolean read;

	memset(variant, 0, sizeof(*variant));
	if (!file)
	{
		snprintf(why, (size_t)why_size, "out of memory");
		return FALSE;
	}
	read = h3sf_blf_read(data, size, &blf, reason, sizeof(reason)) && h3sf_map_variant_read(data, &blf, file, reason, sizeof(reason));
	if (read)
		x360_from_file(file, variant);
	else
		snprintf(why, (size_t)why_size, "%s", reason);
	free(file);
	return read;
}

/* ---------- which variant */

static struct
{
	pthread_mutex_t lock;
	boolean chosen;
	char name[256];
	/* (what was last logged: once for each map and outcome, not for each of a level's readers) */
	char logged[512];
	/* (the variant last laid over a map, or its plain one: h3_map_variant_applied_get) */
	struct h3_map_variant_applied applied;
	/* (the map whose Forge folder is looked in too: the cache opened last) */
	char folder_map[32];
	/* (the file of the variant last laid over a map, and that map; the maps folder the cache opened last was in) */
	char applied_file[900];
	char applied_file_map[32];
	/* (the multiplayer map opened last and its id: which imported variants are its) */
	char opened_map[32];
	unsigned long opened_map_id;
	char maps_directory[900];
	/* (a machine that joined a network game: the host's variant, h3_map_variant_host_set) */
	boolean host_chosen;
	char host_name[900];
} h3mv = { PTHREAD_MUTEX_INITIALIZER, FALSE, "", "" };

/* (Forge's save) what a saved variant is made from, kept as a multiplayer map opens: the variant laid over it, or
one of the map's in the folders with its changes taken off; where each of its objects is on the map now; each
quota's object's tag path */
static struct
{
	char map[32];
	boolean have;
	struct h3_map_variant variant;
	boolean positioned[H3_MAP_VARIANT_MAXIMUM_OBJECTS];
	float position[H3_MAP_VARIANT_MAXIMUM_OBJECTS][3];
	char quota_path[H3_MAP_VARIANT_MAXIMUM_QUOTAS][H3_MAP_VARIANT_PATH_SIZE];
} h3mv_base;

void h3_map_variant_select(
	char const *name)
{
	pthread_mutex_lock(&h3mv.lock);
	h3mv.chosen = TRUE;
	snprintf(h3mv.name, sizeof(h3mv.name), "%s", name ? name : "");
	pthread_mutex_unlock(&h3mv.lock);
}

void h3_map_variant_host_set(
	char const *path)
{
	pthread_mutex_lock(&h3mv.lock);
	h3mv.host_chosen = TRUE;
	snprintf(h3mv.host_name, sizeof(h3mv.host_name), "%s", path ? path : "");
	pthread_mutex_unlock(&h3mv.lock);
}

void h3_map_variant_host_clear(
	void)
{
	pthread_mutex_lock(&h3mv.lock);
	h3mv.host_chosen = FALSE;
	h3mv.host_name[0] = 0;
	pthread_mutex_unlock(&h3mv.lock);
}

boolean h3_map_variant_host_get(
	char *path,
	size_t size)
{
	boolean chosen;

	pthread_mutex_lock(&h3mv.lock);
	chosen = h3mv.host_chosen;
	if (path && size)
		snprintf(path, size, "%s", chosen ? h3mv.host_name : "");
	pthread_mutex_unlock(&h3mv.lock);
	return chosen;
}

static void selected_get(char *out, size_t size)
{
	pthread_mutex_lock(&h3mv.lock);
	if (h3mv.host_chosen)
		snprintf(out, size, "%s", h3mv.host_name);
	else if (h3mv.chosen)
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

boolean h3_map_variant_applied_get(
	char const *map_name,
	struct h3_map_variant_applied *applied)
{
	boolean have;

	pthread_mutex_lock(&h3mv.lock);
	have = map_name && h3mv.applied.map[0] && !strcasecmp(h3mv.applied.map, map_name);
	if (have && applied)
		*applied = h3mv.applied;
	pthread_mutex_unlock(&h3mv.lock);
	return have;
}

/* (a map opened with no variant laid over it: what was kept of an earlier one of that map goes) */
static void applied_forget(char const *map_name)
{
	pthread_mutex_lock(&h3mv.lock);
	if (map_name && !strcasecmp(h3mv.applied.map, map_name))
		h3mv.applied.map[0] = 0;
	if (map_name && !strcasecmp(h3mv.applied_file_map, map_name))
		h3mv.applied_file_map[0] = 0;
	pthread_mutex_unlock(&h3mv.lock);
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
	/* (the game's two beside the maps folder, one in it, Forge's own for the map: <save root>/forge/<map>, and the
	player's imported ones: <save root>/forge/imported) */
	NUMBER_OF_VARIANT_FOLDERS = 5,
	/* the most files a folder is looked through for */
	VARIANT_FOLDER_MAXIMUM_FILES = 1024,
	VARIANT_FILE_NAME_SIZE = 96,
};

/* the folder's path on this machine, with no separator at its end */
static void folder_path(char const *maps_directory, unsigned folder, char *out, size_t size)
{
	if (folder == 4)
	{
		h3_map_variant_import_folder(out, size);
		return;
	}
	if (folder == 3)
	{
		char const *forge = platform_folder(_port_folder_forge);
		char map[32];

		pthread_mutex_lock(&h3mv.lock);
		snprintf(map, sizeof(map), "%s", h3mv.folder_map);
		pthread_mutex_unlock(&h3mv.lock);
#ifdef _WIN32
		snprintf(out, size, "%s\\%s", forge && map[0] ? forge : "?", map[0] ? map : "?");
#else
		snprintf(out, size, "%s/%s", forge && map[0] ? forge : "/nonexistent", map[0] ? map : "-");
#endif
		return;
	}
	{
#ifdef _WIN32
	/* (the port's file calls take the game's path and find its folder themselves, xbox_files.c) */
	static char const *const folders[3] = { "..\\map_variants", "..\\hopper_map_variants", "map_variants" };
	size_t length = strlen(maps_directory);

	snprintf(out, size, "%s%s%s", maps_directory, length && maps_directory[length - 1] == '\\' ? "" : "\\", folders[folder]);
#else
	static char const *const folders[3] = { "../map_variants", "../hopper_map_variants", "map_variants" };
	char host[1024];
	size_t length;

	platform_translate_path(maps_directory, host, sizeof(host));
	length = strlen(host);
	while (length > 1 && host[length - 1] == '/')
		host[--length] = 0;
	snprintf(out, size, "%s/%s", host, folders[folder]);
#endif
	}
}

void h3_map_variant_import_folder(char *out, size_t size)
{
	char const *forge = platform_folder(_port_folder_forge);

#ifdef _WIN32
	snprintf(out, size, "%s\\imported", forge ? forge : "?");
#else
	snprintf(out, size, "%s/imported", forge ? forge : "/nonexistent");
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

long h3_map_variant_imported_list(
	char const *map_name,
	struct h3_map_variant_name *names,
	long maximum)
{
	struct h3_map_variant *variant = malloc(sizeof(*variant));
	char (*files)[VARIANT_FILE_NAME_SIZE] = malloc(sizeof(*files) * VARIANT_FOLDER_MAXIMUM_FILES);
	char folder[1100], path[1300], why[96];
	unsigned long map_id = 0;
	boolean known;
	long count = 0, n, i;

	pthread_mutex_lock(&h3mv.lock);
	known = map_name && h3mv.opened_map[0] && !strcasecmp(h3mv.opened_map, map_name);
	if (known)
		map_id = h3mv.opened_map_id;
	pthread_mutex_unlock(&h3mv.lock);
	if (variant && files && known)
	{
		h3_map_variant_import_folder(folder, sizeof(folder));
		n = folder_names(folder, files, VARIANT_FOLDER_MAXIMUM_FILES);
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

boolean h3_map_variant_file(
	char const *map_name,
	char const *maps_directory_known,
	char *path,
	size_t size)
{
	char name[256], maps_directory[900];
	char (*files)[VARIANT_FILE_NAME_SIZE];
	unsigned f;
	boolean found = FALSE;

	path[0] = 0;
	selected_get(name, sizeof(name));
	if (!name[0])
		return FALSE;
	pthread_mutex_lock(&h3mv.lock);
	if (map_name && h3mv.applied_file_map[0] && !strcasecmp(h3mv.applied_file_map, map_name) && h3mv.applied_file[0])
	{
		snprintf(path, size, "%s", h3mv.applied_file);
		found = TRUE;
	}
	snprintf(maps_directory, sizeof(maps_directory), "%s", h3mv.maps_directory);
	pthread_mutex_unlock(&h3mv.lock);
	if (found)
		return TRUE;
	if (!maps_directory[0] && maps_directory_known)
		snprintf(maps_directory, sizeof(maps_directory), "%s", maps_directory_known);
	if (strchr(name, '/') || strchr(name, '\\'))
	{
		snprintf(path, size, "%s", name);
		return TRUE;
	}
	if (!maps_directory[0])
		return FALSE;
	files = malloc(sizeof(*files) * VARIANT_FOLDER_MAXIMUM_FILES);
	if (!files)
		return FALSE;
	for (f = 0; f < NUMBER_OF_VARIANT_FOLDERS && !found; f++)
	{
		char folder[1100], wanted[VARIANT_FILE_NAME_SIZE + 8];
		long n = folder_names((folder_path(maps_directory, f, folder, sizeof(folder)), folder), files, VARIANT_FOLDER_MAXIMUM_FILES);
		long i;

		snprintf(wanted, sizeof(wanted), "%s%s", name, name_is_variant_file(name) ? "" : ".mvar");
		for (i = 0; i < n; i++)
		{
			if (strcasecmp(files[i], wanted))
				continue;
			file_path(folder, files[i], path, size);
			found = TRUE;
			break;
		}
	}
	free(files);
	return found;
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

/* ---------- an Xbox 360 file's quotas made this map's */

/* the map's sandbox palettes, in the order the original makes a variant's quotas of them: each entry's palette and
index (this reader's quota id), its tag as the map file numbers it, its tag here, its most allowed and price */
struct x360_entry
{
	unsigned palette, index;
	unsigned long datum;
	long tag;
	unsigned char most;
	float price;
};

static long x360_entries(struct h3_cache *cache, unsigned long scenario, struct x360_entry *entries, long maximum)
{
	long n = 0, count, i;
	unsigned palette;

	for (palette = 1; palette <= 7; palette++)
	{
		unsigned long block;

		if (!h3_cache_block(cache, scenario + H3MV_VARIANT_PALETTE + 0xC * (palette - 1), H3MV_VARIANT_PALETTE_SIZE, &count, &block))
			continue;
		for (i = 0; i < count && n < maximum; i++)
		{
			unsigned long element = block + H3MV_VARIANT_PALETTE_SIZE * (unsigned long)i;
			unsigned long most = h3_cache_read32(cache, element + 0x14);
			struct x360_entry *e = &entries[n++];

			e->palette = palette;
			e->index = (unsigned)i;
			e->datum = h3_cache_read32(cache, element + 0xC);
			e->tag = h3_cache_reference(cache, element);
			e->most = (unsigned char)(most == 0 || most > 255 ? 255 : most);
			e->price = h3_cache_readf(cache, element + 0x18);
		}
	}
	return n;
}

/* (the palettes an object of a multiplayer type can be from, a bit for each of palettes 1 to 7: vehicles, weapons,
equipment, scenery, teleporters, goals, spawners; 0: any - an ordinary object, type 0, is of any palette in the files,
equipment and scenery alike) */
static unsigned x360_type_palettes(unsigned char type)
{
	switch (type)
	{
	case 1: return 1u << 2;
	/* (the grenades are the equipment palette's first kinds) */
	case 2: return (1u << 2) | (1u << 3);
	case 4: return (1u << 2) | (1u << 3);
	case 5: return 1u << 3;
	case 6: case 7: case 8: return 1u << 1;
	case 9: case 10: case 11: return 1u << 5;
	case 0: return 0;
	default: return (1u << 4) | (1u << 6) | (1u << 7);
	}
}

/* K kinds (each its most allowed, price and the palettes it may be of: a bit each, 0 any) laid on N palette entries in
order, an entry passed over where the kinds' side lacks it (the Collection added kinds at palettes' ends). Of the ways
to lay them, the one where most kinds fit their entry - its most allowed and its price -, never an entry of a palette
ruled out; of equal ways, each kind on the earliest entry (the entries passed over the latest). map[k]: kind k's entry;
fits: how many fit. FALSE: no way */
static boolean order_lay(long K, unsigned char const *most, float const *price, unsigned const *palettes, struct x360_entry const *entries,
	long N, long *map, long *fits)
{
	/* (score[k][e]: the best of the first k kinds laid within the first e entries; NONE: no way) */
	long *score = malloc(sizeof(*score) * (size_t)(K + 1) * (size_t)(N + 1));
	long k, e;
	boolean ok;

	*fits = 0;
	if (!score)
		return FALSE;
#define ORDER_SCORE(k, e) score[(k) * (N + 1) + (e)]
	for (e = 0; e <= N; e++)
		ORDER_SCORE(0, e) = 0;
	for (k = 1; k <= K; k++)
	{
		ORDER_SCORE(k, 0) = NONE;
		for (e = 1; e <= N; e++)
		{
			struct x360_entry const *entry = &entries[e - 1];
			long best = ORDER_SCORE(k, e - 1), laid = NONE;

			if (ORDER_SCORE(k - 1, e - 1) != NONE && (!palettes[k - 1] || (palettes[k - 1] & (1u << entry->palette))))
				laid = ORDER_SCORE(k - 1, e - 1) + (entry->most == most[k - 1]) + (fabsf(entry->price - price[k - 1]) < 0.01f) * 2;
			ORDER_SCORE(k, e) = laid != NONE && laid >= best ? laid : best;
		}
	}
	ok = ORDER_SCORE(K, N) != NONE;
	for (k = K, e = N; ok && k > 0 && e > 0; e--)
	{
		struct x360_entry const *entry = &entries[e - 1];

		if (ORDER_SCORE(k, e - 1) == ORDER_SCORE(k, e))
			continue;
		map[k - 1] = e - 1;
		*fits += entry->most == most[k - 1] && fabsf(entry->price - price[k - 1]) < 0.01f;
		k--;
	}
#undef ORDER_SCORE
	free(score);
	return ok && k == 0;
}

/* an Xbox 360 file's quotas made this map's palettes' (FALSE, why: they don't fit it); how says by what */
static boolean x360_resolve(struct h3_cache *cache, unsigned long scenario, struct h3_map_variant *variant, char *why, size_t why_size,
	char *how, size_t how_size)
{
	struct x360_entry *entries = malloc(sizeof(*entries) * H3_MAP_VARIANT_MAXIMUM_QUOTAS * 2);
	long map[H3_MAP_VARIANT_MAXIMUM_QUOTAS];
	unsigned palettes[H3_MAP_VARIANT_MAXIMUM_QUOTAS];
	long n, k, e, skipped = 0, found = 0, i;
	unsigned long hash = 0;
	boolean same_file, ok = FALSE;

	if (!entries)
	{
		snprintf(why, why_size, "out of memory");
		return FALSE;
	}
	n = x360_entries(cache, scenario, entries, H3_MAP_VARIANT_MAXIMUM_QUOTAS * 2);
	same_file = h3_cache_map_signature_hash(cache, &hash) && hash == variant->header.checksum;
	/* (which palettes each quota can be from, by the types of the placed objects of it) */
	memset(palettes, 0, sizeof(palettes));
	for (i = 0; i < variant->object_count; i++)
	{
		struct h3_map_variant_object const *o = &variant->objects[i];

		if (o->exists && o->placed && o->quota >= 0 && o->quota < variant->quota_count)
			palettes[o->quota] |= x360_type_palettes(o->type);
	}
	/* the same map file: each quota's tag is one of its palettes' */
	if (same_file)
	{
		for (k = 0; k < variant->quota_count; k++)
		{
			map[k] = NONE;
			for (e = 0; e < n && map[k] == NONE; e++)
			{
				if (entries[e].datum == variant->quotas[k].id)
					map[k] = e;
			}
			found += map[k] != NONE;
		}
		ok = found == variant->quota_count;
		if (ok)
			snprintf(how, how_size, "saved on this map file (its checksum %08lX): %ld quotas by their tags", hash, variant->quota_count);
	}
	/* another copy of the map: the quotas laid on the palettes' entries in order - the original makes a variant's quotas
	of them so -, an entry this map has that the file's map didn't passed over (the Collection added kinds at palettes'
	ends). Of the ways to lay them, the one where most quotas fit their entry: its most allowed and its price, as the
	original copied them in; never an entry of a palette its placed objects' types rule out. Half must fit (the
	Collection changed many kinds' prices and most allowed: of a Foundry variant's 155, 116 fit) */
	if (!ok && variant->quota_count <= n)
	{
		long const K = variant->quota_count, N = n;
		unsigned char most[H3_MAP_VARIANT_MAXIMUM_QUOTAS];
		float price[H3_MAP_VARIANT_MAXIMUM_QUOTAS];
		long fits = 0;

		for (k = 0; k < K; k++)
		{
			most[k] = variant->quotas[k].most;
			price[k] = variant->quotas[k].price;
		}
		ok = order_lay(K, most, price, palettes, entries, N, map, &fits);
		skipped = N - K;
		if (ok && fits * 2 < K)
		{
			snprintf(why, why_size, "its quotas don't fit this map's palettes (%ld of its %ld match an entry's most allowed and price; "
				"this map's palettes have %ld kinds)", fits, K, N);
			ok = FALSE;
		}
		else if (ok)
		{
			snprintf(how, how_size, "saved on another copy of the map (checksum %08lX, this map's %s): its %ld quotas laid on map %lu's "
				"palettes in order, %ld of them fitting their entry's most allowed and price%s", variant->header.checksum,
				h3_cache_is_x360(cache) ? "another" : "unknown: the Collection's", K, variant->map_id, fits,
				skipped ? ", passing over kinds this map's palettes have that the file's didn't" : "");
		}
		else
			snprintf(why, why_size, "its quotas don't fit this map's palettes (no way to lay them that its objects' types allow)");
	}
	else if (!ok)
	{
		snprintf(why, why_size, "it has %ld quotas, more than this map's palettes have kinds (%ld): another map's", variant->quota_count, n);
	}
	if (ok)
	{
		for (k = 0; k < variant->quota_count; k++)
			variant->quotas[k].id = ((unsigned long)entries[map[k]].palette << 16) | entries[map[k]].index;
		variant->x360 = FALSE;
	}
	free(entries);
	return ok;
}

/* ---------- a variant written as an Xbox 360 file */

/* the folder of the player's Xbox 360 maps, beside the Collection's: a folder of the data folder, maps_halo3_x360
(HALO_H3_X360_MAPS: another folder's name), as the game's files name it */
static void x360_maps_folder(char *out, size_t size)
{
	char const *folder = getenv("HALO_H3_X360_MAPS");
	char name[64];
	size_t k;

	snprintf(name, sizeof(name), "%s", folder && folder[0] ? folder : "maps_halo3_x360");
	/* (a plain folder name: no drive, no parent, no separator) */
	for (k = 0; name[k]; k++)
	{
		if (!(isalnum((unsigned char)name[k]) || name[k] == '_' || name[k] == '-'))
		{
			out[0] = 0;
			return;
		}
	}
	snprintf(out, size, "d:\\%s\\", name);
}

/* (a map's scenario's own objects: as many as its placements, which a variant's first objects are) */
static long scenario_object_count(struct h3_cache *cache, unsigned long scenario)
{
	long total = 0, count;
	unsigned b;

	for (b = 0; b < NUMBER_OF_H3MV_BLOCKS; b++)
	{
		unsigned long elements;

		if (!h3_cache_block(cache, scenario + h3mv_blocks[b].placements, h3mv_blocks[b].size, &count, &elements))
			return NONE;
		total += count;
	}
	return total;
}

/* (the scenario of a map opened, its address; 0 none) */
static unsigned long scenario_of(struct h3_cache *cache)
{
	struct h3_cache_tag tag;
	char const *path = h3_cache_scenario_path(cache);

	if (!path || !h3_cache_tag_get(cache, h3_cache_find_tag(cache, 'scnr', path), &tag))
		return 0;
	return tag.address;
}

/* the Collection's palette entries made the Xbox 360 map's: by their tags' names, else by the order the original makes
a variant's quotas in - the 360 map's entries laid on the Collection's in turn, the kinds the Collection added at
palettes' ends passed over (the reverse of a 360 file's quotas made the Collection's, x360_resolve). to[e]: the 360
entry of Collection entry e, NONE: a kind the 360 map hasn't. how says how many each way */
static boolean x360_entries_matched(struct h3_cache *cache, struct x360_entry const *ours, long n, struct h3_cache *target,
	struct x360_entry const *theirs, long m, long *to, char *why, size_t why_size, char *how, size_t how_size)
{
	long *order = malloc(sizeof(*order) * (size_t)(m ? m : 1));
	long *taken = malloc(sizeof(*taken) * (size_t)(m ? m : 1));
	unsigned char *most = malloc((size_t)(m ? m : 1));
	float *price = malloc(sizeof(*price) * (size_t)(m ? m : 1));
	unsigned *palettes = malloc(sizeof(*palettes) * (size_t)(m ? m : 1));
	long e, f, by_name = 0, by_order = 0, agree = 0, fits = 0, missing = 0;
	boolean ordered = FALSE, ok = FALSE;

	if (!order || !taken || !most || !price || !palettes)
	{
		snprintf(why, why_size, "out of memory");
		goto done;
	}
	for (f = 0; f < m; f++)
	{
		order[f] = NONE;
		taken[f] = NONE;
		most[f] = theirs[f].most;
		price[f] = theirs[f].price;
		palettes[f] = 1u << theirs[f].palette;
	}
	ordered = m <= n && order_lay(m, most, price, palettes, ours, n, order, &fits);
	/* by name: the same tag in the same palette */
	for (e = 0; e < n; e++)
	{
		char const *name = ours[e].tag != NONE ? h3_cache_tag_name(cache, ours[e].tag) : "";

		to[e] = NONE;
		for (f = 0; name[0] && f < m && to[e] == NONE; f++)
		{
			if (taken[f] == NONE && theirs[f].palette == ours[e].palette && theirs[f].tag != NONE &&
				!strcasecmp(h3_cache_tag_name(target, theirs[f].tag), name))
			{
				to[e] = f;
				taken[f] = e;
				by_name++;
				agree += ordered && order[f] == e;
			}
		}
	}
	/* by order, for any the names left: a 360 entry no name took, laid on this one */
	for (f = 0; ordered && f < m; f++)
	{
		if (taken[f] == NONE && to[order[f]] == NONE)
		{
			to[order[f]] = f;
			taken[f] = order[f];
			by_order++;
		}
	}
	for (e = 0; e < n; e++)
		missing += to[e] == NONE;
	if (!by_name && !by_order)
	{
		snprintf(why, why_size, "none of this map's %ld kinds is the Xbox 360 map's (its %ld)", n, m);
		goto done;
	}
	snprintf(how, how_size, "%ld of this map's %ld kinds matched by name, %ld by order%s; the order agrees on %ld of those by name",
		by_name, n, by_order, ordered ? "" : " (no order fits)", agree);
	if (missing)
	{
		size_t length = strlen(how);

		snprintf(how + length, how_size - length, "; %ld are kinds the 360 map hasn't", missing);
	}
	ok = TRUE;
done:
	free(palettes);
	free(price);
	free(most);
	free(taken);
	free(order);
	return ok;
}

/* the 360 map's numbers from an Xbox 360 file of the map the player imported, where the 360 map itself isn't here: such
a file's quotas are every palette entry of the 360 map in order, each with its tag as that map file numbers it, most
allowed and price, and the file keeps the map file's checksum. The Collection's entries are matched to them by order
alone (x360_resolve's order, the other way: the file's quotas laid on this map's entries, which the palettes their
objects' types allow). A file whose numbers are this map's own (written from this map before the 360's were known) is
passed over. theirs/count: the 360 entries (palette 0: unknown); *checksum, *scenario_count the file's; FALSE: none */
static boolean x360_reference(struct x360_entry const *ours, long n, unsigned long map_id, struct x360_entry *theirs, long *count, long *to,
	unsigned long *checksum, long *scenario_count, char *how, size_t how_size)
{
	char folder[900], file[1100];
	char (*names)[VARIANT_FILE_NAME_SIZE] = malloc(sizeof(*names) * VARIANT_FOLDER_MAXIMUM_FILES);
	struct h3_map_variant *reference = malloc(sizeof(*reference));
	unsigned char most[H3_MAP_VARIANT_MAXIMUM_QUOTAS];
	float price[H3_MAP_VARIANT_MAXIMUM_QUOTAS];
	unsigned palettes[H3_MAP_VARIANT_MAXIMUM_QUOTAS];
	long order[H3_MAP_VARIANT_MAXIMUM_QUOTAS];
	long files, f, k, e;
	boolean found = FALSE;

	if (!names || !reference)
	{
		free(names);
		free(reference);
		return FALSE;
	}
	h3_map_variant_import_folder(folder, sizeof(folder));
	files = folder_names(folder, names, VARIANT_FOLDER_MAXIMUM_FILES);
	for (f = 0; f < files && !found; f++)
	{
		char why_not[160];
		long fits = 0, own = 0, i;

		file_path(folder, names[f], file, sizeof(file));
		if (!variant_file_read(file, reference, why_not, (long)sizeof(why_not)) || !reference->x360 || reference->map_id != map_id ||
			reference->quota_count <= 0 || reference->quota_count > n)
		{
			continue;
		}
		memset(palettes, 0, sizeof(palettes));
		for (i = 0; i < reference->object_count; i++)
		{
			struct h3_map_variant_object const *o = &reference->objects[i];

			if (o->exists && o->placed && o->quota >= 0 && o->quota < reference->quota_count)
				palettes[o->quota] |= x360_type_palettes(o->type);
		}
		for (k = 0; k < reference->quota_count; k++)
		{
			most[k] = reference->quotas[k].most;
			price[k] = reference->quotas[k].price;
		}
		if (!order_lay(reference->quota_count, most, price, palettes, ours, n, order, &fits) || fits * 2 < reference->quota_count)
			continue;
		for (k = 0; k < reference->quota_count; k++)
			own += reference->quotas[k].id == ours[order[k]].datum;
		if (own == reference->quota_count)
			continue;
		for (e = 0; e < n; e++)
			to[e] = NONE;
		for (k = 0; k < reference->quota_count; k++)
		{
			memset(&theirs[k], 0, sizeof(theirs[k]));
			theirs[k].palette = ours[order[k]].palette;
			theirs[k].index = (unsigned)k;
			theirs[k].datum = reference->quotas[k].id;
			theirs[k].tag = NONE;
			theirs[k].most = reference->quotas[k].most;
			theirs[k].price = reference->quotas[k].price;
			to[order[k]] = k;
		}
		*count = reference->quota_count;
		*checksum = reference->header.checksum;
		*scenario_count = reference->scenario_count;
		snprintf(how, how_size, "the 360 map's numbers from the imported Xbox 360 file %s (checksum %08lX): this map's %ld kinds laid on its "
			"%ld by order, %ld fitting their most allowed and price; %ld are kinds the 360 map hasn't", names[f], *checksum, n,
			reference->quota_count, fits, n - reference->quota_count);
		found = TRUE;
	}
	free(reference);
	free(names);
	return found;
}

/* the variant laid over the map written as the Xbox 360 saves one (HALO_H3_MAP_VARIANT_WRITE_X360, and Forge's export):
its quotas the 360 map's sandbox palettes in order, each with its tag as the 360 map file numbers it, and that file's
checksum. On an Xbox 360 map those are its own. On the Collection's they are the player's 360 copy's
(the data folder's maps_halo3_x360): its kinds matched to this map's (x360_entries_matched); an object of a kind the 360 map hasn't is
left out, and a 360 copy whose scenario has another count of objects is refused. A variant is never written with this
map's numbers where they aren't the 360 map's. *dropped: the objects left out; how: how the kinds were matched */
static boolean x360_write(struct h3_cache *cache, unsigned long scenario, struct h3_map_variant const *variant, char const *path,
	char *why, size_t why_size, long *dropped, char *how, size_t how_size)
{
	struct h3sf_map_variant *file = malloc(sizeof(*file));
	struct x360_entry *entries = malloc(sizeof(*entries) * H3_MAP_VARIANT_MAXIMUM_QUOTAS * 2);
	struct x360_entry *theirs = malloc(sizeof(*theirs) * H3_MAP_VARIANT_MAXIMUM_QUOTAS * 2);
	long *to = malloc(sizeof(*to) * H3_MAP_VARIANT_MAXIMUM_QUOTAS * 2);
	unsigned char *bytes = malloc(H3SF_MAP_VARIANT_FILE_SIZE);
	long remap[H3_MAP_VARIANT_MAXIMUM_QUOTAS];
	struct h3_map_variant_header const *h = &variant->header;
	struct h3sf_metadata *m;
	struct h3_cache *target = NULL;
	unsigned long target_scenario;
	long n, count, i, q, e, left_out = 0;
	unsigned long hash = 0;
	boolean written = FALSE, own = h3_cache_is_x360(cache);
	int k;

	if (dropped)
		*dropped = 0;
	if (how && how_size)
		how[0] = 0;
	if (!file || !entries || !theirs || !to || !bytes)
	{
		snprintf(why, why_size, "out of memory");
		goto done;
	}
	n = x360_entries(cache, scenario, entries, H3_MAP_VARIANT_MAXIMUM_QUOTAS * 2);
	/* the Xbox 360 map whose numbers the file has: this one, or the player's 360 copy of it */
	if (own)
	{
		target = cache;
		target_scenario = scenario;
		h3_cache_map_signature_hash(cache, &hash);
		for (e = 0; e < n; e++)
		{
			theirs[e] = entries[e];
			to[e] = e;
		}
		count = n;
		if (how && how_size)
			snprintf(how, how_size, "this Xbox 360 map's own numbers");
	}
	else
	{
		char folder[600], why_not[200];

		why_not[0] = 0;
		x360_maps_folder(folder, sizeof(folder));
		if (folder[0] && (target = h3_cache_open(folder, h3_cache_name(cache), why_not, sizeof(why_not))) != NULL && !h3_cache_is_x360(target))
		{
			snprintf(why_not, sizeof(why_not), "%s/%s.map is not an Xbox 360 map", folder, h3_cache_name(cache));
			h3_cache_close(target);
			target = NULL;
		}
		/* (no 360 copy of the map: an Xbox 360 file of it the player imported gives its numbers) */
		if (!target)
		{
			long reference_objects = NONE;

			if (!x360_reference(entries, n, variant->map_id, theirs, &count, to, &hash, &reference_objects, how, how_size))
			{
				snprintf(why, why_size, "this is the Collection's map, which numbers its objects its own way, and neither the Xbox 360 "
					"copy of %s.map (in the data folder's maps_halo3_x360, or HALO_H3_X360_MAPS's folder%s%s) nor an imported 360 file of it is here "
					"to give the 360's numbers", h3_cache_name(cache), why_not[0] ? ": " : "", why_not);
				goto done;
			}
			if (reference_objects != variant->scenario_count)
			{
				snprintf(why, why_size, "the imported 360 file's map has %ld objects of its own, this map's %ld: the variant's first "
					"objects can't be the 360's", reference_objects, variant->scenario_count);
				goto done;
			}
			goto numbered;
		}
		if (!(target_scenario = scenario_of(target)))
		{
			snprintf(why, why_size, "the Xbox 360 copy's scenario is not read");
			goto done;
		}
		if (h3_cache_read32(target, target_scenario + H3MV_SCNR_MAP_ID) != variant->map_id)
		{
			snprintf(why, why_size, "the Xbox 360 copy of %s.map is map %lu, the variant's %lu", h3_cache_name(cache),
				h3_cache_read32(target, target_scenario + H3MV_SCNR_MAP_ID), variant->map_id);
			goto done;
		}
		if (scenario_object_count(target, target_scenario) != variant->scenario_count)
		{
			snprintf(why, why_size, "the Xbox 360 copy's scenario has %ld objects of its own, this map's %ld: the variant's first "
				"objects can't be the 360's", scenario_object_count(target, target_scenario), variant->scenario_count);
			goto done;
		}
		count = x360_entries(target, target_scenario, theirs, H3_MAP_VARIANT_MAXIMUM_QUOTAS * 2);
		if (!x360_entries_matched(cache, entries, n, target, theirs, count, to, why, why_size, how, how_size))
			goto done;
		h3_cache_map_signature_hash(target, &hash);
	}
numbered:
	if (count > H3SF_MAP_VARIANT_QUOTAS)
	{
		snprintf(why, why_size, "the map's palettes have %ld kinds, more than a 360 file holds", count);
		goto done;
	}
	memset(file, 0, sizeof(*file));
	file->header.build_number = 11855;
	file->header.scenario_slot = 0xFFFF;
	m = &file->metadata;
	m->unique_id = h->id;
	for (k = 0; k < 16; k++)
		m->name[k] = h->title[k];
	memcpy(m->description, h->description, sizeof(m->description) - 1);
	memcpy(m->author, h->author, sizeof(m->author) - 1);
	m->file_type = 10;
	m->author_is_online = h->flag;
	m->author_id = h->owner;
	m->size_in_bytes = H3SF_MAP_VARIANT_FILE_SIZE;
	m->date = h->date;
	m->length_seconds = (int32_t)h->length;
	m->campaign_id = (int32_t)h->campaign;
	m->map_id = (int32_t)variant->map_id;
	m->game_engine_type = h->engine;
	m->campaign_difficulty = h->difficulty;
	m->campaign_insertion_point = h->hopper;
	m->game_id = h->game;
	file->header.metadata = *m;
	file->version = H3SF_MAP_VARIANT_VERSION;
	file->scenario_objects = (int16_t)variant->scenario_count;
	file->variant_objects = (int16_t)variant->object_count;
	file->quota_count = (int16_t)count;
	file->map_id = (int32_t)variant->map_id;
	memcpy(file->bounds, variant->bounds, sizeof(file->bounds));
	file->engine_subtype = h->kind;
	file->budget = variant->budget;
	file->spent = variant->spent;
	file->built_in = h->built_in;
	file->map_signature_hash = (uint32_t)hash;
	for (k = 0; k < H3SF_OBJECT_TYPES; k++)
		file->type_start[k] = (int16_t)((int)h->starts[k] - 1);
	for (k = 0; k < H3SF_SIMULATION_INDICES; k++)
		file->simulation[k] = -1;
	/* the quotas: every palette entry of the 360 map, with what the variant's own quota of it says */
	for (e = 0; e < count; e++)
	{
		struct h3sf_map_variant_quota *fq = &file->quotas[e];

		fq->definition = (uint32_t)theirs[e].datum;
		fq->maximum_allowed = theirs[e].most;
		fq->price = theirs[e].price;
	}
	for (q = 0; q < variant->quota_count; q++)
	{
		long tag = quota_tag(cache, scenario, variant, q);
		unsigned long id = variant->quotas[q].id;

		remap[q] = NONE;
		for (e = 0; e < n && remap[q] == NONE; e++)
		{
			if (((unsigned long)entries[e].palette << 16 | entries[e].index) == id || (id >> 16 > 7 && tag != NONE && entries[e].tag == tag))
				remap[q] = to[e];
		}
		if (remap[q] != NONE && (id >> 16) >= 1 && (id >> 16) <= 7)
		{
			struct h3sf_map_variant_quota *fq = &file->quotas[remap[q]];

			fq->minimum = variant->quotas[q].minimum;
			fq->maximum = variant->quotas[q].maximum;
			fq->placed = variant->quotas[q].count;
			/* (the 360 map's own most allowed and price: the Collection changed many) */
			if (own)
			{
				fq->maximum_allowed = variant->quotas[q].most;
				fq->price = variant->quotas[q].price;
			}
		}
	}
	for (i = 0; i < H3SF_MAP_VARIANT_OBJECTS; i++)
	{
		struct h3sf_map_variant_object *fo = &file->objects[i];
		struct h3_map_variant_object const *o = &variant->objects[i];

		fo->object_index = fo->helper_object_index = fo->quota = -1;
		fo->parent_id = 0xFFFFFFFFu;
		fo->parent_bsp = -1;
		fo->parent_type = fo->parent_source = -1;
		fo->placement_flags = 0x0C;
		fo->team = 9;
		if (i >= variant->object_count || !o->exists)
			continue;
		/* (an object the variant added, of a kind the 360 map hasn't: left out) */
		if (i >= variant->scenario_count && o->quota >= 0 && o->quota < variant->quota_count && remap[o->quota] == NONE)
		{
			left_out++;
			continue;
		}
		fo->flags = o->flags;
		fo->quota = o->quota >= 0 && o->quota < variant->quota_count ? (int32_t)remap[o->quota] : -1;
		if (o->has_parent)
		{
			fo->parent_id = (uint32_t)(o->parent >> 32);
			fo->parent_bsp = (int16_t)(o->parent >> 16);
			fo->parent_type = (int8_t)(o->parent >> 8);
			fo->parent_source = (int8_t)o->parent;
		}
		if (!o->placed)
			continue;
		for (k = 0; k < 3; k++)
		{
			fo->position[k] = o->position[k];
			fo->forward[k] = o->forward[k];
			fo->up[k] = o->up[k];
		}
		fo->type = o->type;
		fo->placement_flags = o->mp_flags;
		fo->engine_flags = o->engines;
		fo->shared = o->shared;
		fo->spawn_seconds = o->spawn_seconds;
		fo->team = o->team;
		fo->shape = o->shape;
		fo->width = o->width;
		fo->length = o->length;
		fo->top = o->top;
		fo->bottom = o->bottom;
	}
	if (h3sf_map_variant_write(file, bytes, H3SF_MAP_VARIANT_FILE_SIZE) != H3SF_MAP_VARIANT_FILE_SIZE)
	{
		snprintf(why, why_size, "it could not be made");
		goto done;
	}
	{
		FILE *out;

#ifdef _WIN32
		out = fopen(path, "wb");
#else
#pragma push_macro("fopen")
#undef fopen
		out = fopen(path, "wb");
#pragma pop_macro("fopen")
#endif
		if (!out)
		{
			snprintf(why, why_size, "%s can't be written", path);
			goto done;
		}
		written = fwrite(bytes, 1, H3SF_MAP_VARIANT_FILE_SIZE, out) == H3SF_MAP_VARIANT_FILE_SIZE;
		written = fclose(out) == 0 && written;
		if (!written)
			snprintf(why, why_size, "%s was not written whole", path);
	}
	if (dropped)
		*dropped = left_out;
done:
	if (target && target != cache)
		h3_cache_close(target);
	free(bytes);
	free(to);
	free(theirs);
	free(entries);
	free(file);
	return written;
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

/* what Forge's budget needs of a variant laid over a map: its budget and each priced kind of its Map Variant
palettes (1 to 7) - the most of it the variant reserves, its minimum, how many it holds. The variant's spending
is each such kind's price times its maximum (as the files' own stored spending reads, where their quotas were not
changed after) */
static void applied_keep(struct h3_cache *cache, unsigned long scenario, struct h3_map_variant const *variant)
{
	struct h3_map_variant_applied *kept = malloc(sizeof(*kept));
	long i;

	if (!kept)
		return;
	memset(kept, 0, sizeof(*kept));
	snprintf(kept->map, sizeof(kept->map), "%s", h3_cache_name(cache));
	snprintf(kept->title, sizeof(kept->title), "%s", variant->title);
	kept->budget = variant->budget;
	for (i = 0; i < variant->quota_count && kept->kind_count < H3_MAP_VARIANT_MAXIMUM_KINDS; i++)
	{
		struct h3_map_variant_quota const *q = &variant->quotas[i];
		unsigned palette = (unsigned)(q->id >> 16);
		long tag;
		char const *tag_path;
		struct h3_map_variant_kind *kind;

		if (palette < 1 || palette > 7 || !(q->price > 0.0f))
			continue;
		tag = quota_tag(cache, scenario, variant, i);
		tag_path = tag != NONE ? h3_cache_tag_name(cache, tag) : NULL;
		if (!tag_path || !tag_path[0])
			continue;
		kind = &kept->kinds[kept->kind_count++];
		snprintf(kind->path, sizeof(kind->path), "%s", tag_path);
		kind->minimum = q->minimum;
		kind->maximum = q->maximum;
		kind->count = q->count;
		kind->price = q->price;
	}
	pthread_mutex_lock(&h3mv.lock);
	h3mv.applied = *kept;
	pthread_mutex_unlock(&h3mv.lock);
	free(kept);
}

/* (what a saved variant is made from) kept, its objects' places and its quotas' tag paths with it */
static void base_keep(struct h3_cache *cache, unsigned long scenario, struct h3_map_variant const *variant, float const (*position)[3],
	boolean const *positioned, char const *key)
{
	static char paths[H3_MAP_VARIANT_MAXIMUM_QUOTAS][H3_MAP_VARIANT_PATH_SIZE];
	long q;

	for (q = 0; q < variant->quota_count; q++)
	{
		long tag = quota_tag(cache, scenario, variant, q);
		char const *tag_path = tag != NONE ? h3_cache_tag_name(cache, tag) : NULL;

		snprintf(paths[q], sizeof(paths[q]), "%s", tag_path ? tag_path : "");
	}
	pthread_mutex_lock(&h3mv.lock);
	snprintf(h3mv_base.map, sizeof(h3mv_base.map), "%s", key);
	h3mv_base.variant = *variant;
	memcpy(h3mv_base.position, position, sizeof(h3mv_base.position));
	memcpy(h3mv_base.positioned, positioned, sizeof(h3mv_base.positioned));
	memcpy(h3mv_base.quota_path, paths, sizeof(paths[0]) * (size_t)variant->quota_count);
	h3mv_base.have = TRUE;
	pthread_mutex_unlock(&h3mv.lock);
}

/* (no variant laid over the map) a variant of the map in the folders - its default if there is one - with its
changes taken off, so it is the map as it is: its scenario objects each unchanged where the scenario places it,
none added, each quota's count what is left */
static void base_keep_plain(struct h3_cache *cache, unsigned long scenario, unsigned long map_id, char const *maps_directory,
	char const *key)
{
	struct h3_map_variant *variant = malloc(sizeof(*variant));
	char (*files)[VARIANT_FILE_NAME_SIZE] = malloc(sizeof(*files) * VARIANT_FOLDER_MAXIMUM_FILES);
	float (*position)[3] = calloc(H3_MAP_VARIANT_MAXIMUM_OBJECTS, sizeof(*position));
	boolean *positioned = calloc(H3_MAP_VARIANT_MAXIMUM_OBJECTS, sizeof(*positioned));
	long total = 0, i;
	unsigned f, b;
	boolean found = FALSE;

	if (!variant || !files || !position || !positioned || !maps_directory)
		goto done;
	/* the scenario's objects' places, in the variant's order */
	for (b = 0; b < NUMBER_OF_H3MV_BLOCKS; b++)
	{
		long count;
		unsigned long elements;

		if (!h3_cache_block(cache, scenario + h3mv_blocks[b].placements, h3mv_blocks[b].size, &count, &elements) || count > 0x4000)
			goto done;
		for (i = 0; i < count && total < H3_MAP_VARIANT_MAXIMUM_OBJECTS; i++, total++)
		{
			unsigned char place[12];

			if (h3_cache_read(cache, elements + h3mv_blocks[b].size * (unsigned long)i + H3MV_PLACEMENT_POSITION, 12, place))
			{
				int k;

				for (k = 0; k < 3; k++)
				{
					unsigned long word = get32(place + 4 * k);
					unsigned int word32 = (unsigned int)word;

					memcpy(&position[total][k], &word32, sizeof(float));
				}
				positioned[total] = TRUE;
			}
		}
	}
	/* the default variant ("default_..."), else the first of the map's by file name */
	for (f = 0; f < 3 * 2 && !found; f++)
	{
		char folder[1100], path[1300], why[96];
		long n = folder_names((folder_path(maps_directory, f % 3, folder, sizeof(folder)), folder), files, VARIANT_FOLDER_MAXIMUM_FILES);

		for (i = 0; i < n && !found; i++)
		{
			if (f < 3 && strncasecmp(files[i], "default_", 8))
				continue;
			file_path(folder, files[i], path, sizeof(path));
			found = variant_file_read(path, variant, why, sizeof(why)) && variant->map_id == map_id && variant->scenario_count == total;
		}
	}
	if (!found)
		goto done;
	for (i = 0; i < variant->object_count; i++)
	{
		struct h3_map_variant_object *o = &variant->objects[i];

		if (i >= variant->scenario_count)
		{
			memset(o, 0, sizeof(*o));
			continue;
		}
		if (!o->exists)
			continue;
		o->flags = (unsigned short)(o->flags & ~0x22u);
		o->placed = FALSE;
	}
	variant->object_count = variant->scenario_count;
	for (i = 0; i < variant->quota_count; i++)
		variant->quotas[i].count = 0;
	for (i = 0; i < variant->object_count; i++)
	{
		struct h3_map_variant_object const *o = &variant->objects[i];

		if (o->exists && o->quota >= 0 && o->quota < variant->quota_count && variant->quotas[o->quota].count < 255)
			variant->quotas[o->quota].count++;
	}
	base_keep(cache, scenario, variant, (float const (*)[3])position, positioned, key);
done:
	free(positioned);
	free(position);
	free(files);
	free(variant);
}

/* (no variant laid over the map) what the map starts Forge with is its plain variant: its kinds' maximums
spent as Halo 3's own default variants store their spending */
static void applied_keep_plain(struct h3_cache *cache, unsigned long scenario, char const *key)
{
	struct h3_map_variant *variant = malloc(sizeof(*variant));
	boolean have;

	if (!variant)
		return;
	pthread_mutex_lock(&h3mv.lock);
	have = h3mv_base.have && !strcmp(h3mv_base.map, key);
	if (have)
		*variant = h3mv_base.variant;
	pthread_mutex_unlock(&h3mv.lock);
	if (have)
		applied_keep(cache, scenario, variant);
	free(variant);
}

/* (h3_map_variant_cache_opened) the selected map variant, if it is this map's, laid over the scenario */
/* the places of the placements the variant laid last wrote (the map's it moved or changed, and its own): theirs are
the variant's spare clips (h3_placement_rules.h); the map's other placements keep their tags' */
static float h3mv_written[640][3];
static long h3mv_written_count;

static void variant_written(float const *position)
{
	if (h3mv_written_count < (long)(sizeof(h3mv_written) / sizeof(h3mv_written[0])))
		memcpy(h3mv_written[h3mv_written_count++], position, sizeof(h3mv_written[0]));
}

static void variant_lay(
	struct h3_cache *cache,
	char const *maps_directory)
{
	char name[256], file[900], why[160], line[900], how[320];
	char const *path;
	struct h3_cache_tag scenario_tag;
	unsigned long scenario, map_id;
	struct h3_map_variant *variant = NULL;
	struct block_copy blocks[NUMBER_OF_H3MV_BLOCKS];
	long slot_block[H3_MAP_VARIANT_MAXIMUM_OBJECTS], slot_index[H3_MAP_VARIANT_MAXIMUM_OBJECTS];
	/* (static: the level's loader opens one map at a time) */
	static float base_position[H3_MAP_VARIANT_MAXIMUM_OBJECTS][3];
	static boolean base_positioned[H3_MAP_VARIANT_MAXIMUM_OBJECTS];
	long total = 0, moved = 0, removed = 0, added = 0, skipped = 0, i;
	unsigned b;
	boolean ok = TRUE, base_known;
	char base_key[300];

	if (!cache)
		return;
	selected_get(name, sizeof(name));
	pthread_mutex_lock(&h3mv.lock);
	if (maps_directory)
		snprintf(h3mv.maps_directory, sizeof(h3mv.maps_directory), "%s", maps_directory);
	pthread_mutex_unlock(&h3mv.lock);
	path = h3_cache_scenario_path(cache);
	/* (multiplayer maps alone have variants) */
	if (!path || (!strstr(path, "\\multi\\") && !strstr(path, "\\dlc\\")))
		return;
	/* (none laid over it unless one is below) */
	applied_forget(h3_cache_name(cache));
	pthread_mutex_lock(&h3mv.lock);
	snprintf(h3mv.folder_map, sizeof(h3mv.folder_map), "%s", h3_cache_name(cache));
	pthread_mutex_unlock(&h3mv.lock);
	if (!h3_cache_tag_get(cache, h3_cache_find_tag(cache, 'scnr', path), &scenario_tag) || !scenario_tag.address)
		return;
	scenario = scenario_tag.address;
	map_id = h3_cache_read32(cache, scenario + H3MV_SCNR_MAP_ID);
	/* (what Forge's save makes a variant from, once for each map and selection: a level opens its map more than once) */
	snprintf(base_key, sizeof(base_key), "%s|%s", h3_cache_name(cache), name);
	pthread_mutex_lock(&h3mv.lock);
	base_known = h3mv_base.have && !strcmp(h3mv_base.map, base_key);
	if (!base_known)
		h3mv_base.have = FALSE;
	pthread_mutex_unlock(&h3mv.lock);
	if (!name[0])
	{
		if (!base_known)
			base_keep_plain(cache, scenario, map_id, maps_directory, base_key);
		applied_keep_plain(cache, scenario, base_key);
		return;
	}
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
		if (!base_known)
			base_keep_plain(cache, scenario, map_id, maps_directory, base_key);
		applied_keep_plain(cache, scenario, base_key);
		return;
	}
	why[0] = 0;
	how[0] = 0;
	/* (an Xbox 360 file: its quotas made this map's palettes', or it is not used) */
	if (variant->x360 && !x360_resolve(cache, scenario, variant, why, sizeof(why), how, sizeof(how)))
		ok = FALSE;
	memset(base_positioned, 0, sizeof(base_positioned));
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
				variant_written(o->position);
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
			variant_written(o->position);
			copy->count++;
			copy->changed = TRUE;
			added++;
			base_positioned[i] = TRUE;
			memcpy(base_position[i], o->position, sizeof(base_position[i]));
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
			applied_keep(cache, scenario, variant);
			pthread_mutex_lock(&h3mv.lock);
			snprintf(h3mv.applied_file, sizeof(h3mv.applied_file), "%s", file);
			snprintf(h3mv.applied_file_map, sizeof(h3mv.applied_file_map), "%s", h3_cache_name(cache));
			pthread_mutex_unlock(&h3mv.lock);
		}
		if (ok && !base_known)
		{
			for (i = 0; i < variant->scenario_count; i++)
			{
				unsigned char const *element = blocks[slot_block[i]].elements + h3mv_blocks[slot_block[i]].size * (unsigned long)slot_index[i];
				int k;

				for (k = 0; k < 3; k++)
				{
					unsigned int word = (unsigned int)get32(element + H3MV_PLACEMENT_POSITION + 4 * k);

					memcpy(&base_position[i][k], &word, sizeof(float));
				}
				base_positioned[i] = TRUE;
			}
			base_keep(cache, scenario, variant, (float const (*)[3])base_position, base_positioned, base_key);
		}
		if (ok)
		{
			/* (the placements made, as one number: two files that lay the same objects over a map give the same) */
			unsigned long placements = 2166136261UL;

			for (b = 0; b < NUMBER_OF_H3MV_BLOCKS; b++)
			{
				unsigned long bytes = (unsigned long)blocks[b].count * h3mv_blocks[b].size, n;

				for (n = 0; n < bytes; n++)
					placements = ((placements ^ blocks[b].elements[n]) * 16777619UL) & 0xFFFFFFFFUL;
				for (n = 0; n < (unsigned long)blocks[b].palette_count * H3MV_PALETTE_SIZE; n++)
					placements = ((placements ^ blocks[b].palette[n]) * 16777619UL) & 0xFFFFFFFFUL;
			}
			snprintf(line, sizeof(line), "h3 map variant: %s: \"%s\" (%s) laid over the scenario: of its %ld objects, %ld of the map's "
				"moved or changed, %ld removed, %ld added, %ld of kinds not placed; placements %08lx%s%s%s", h3_cache_name(cache), variant->title,
				leaf, variant->object_count, moved, removed, added, skipped, placements, how[0] ? " (an Xbox 360 file, " : "", how,
				how[0] ? ")" : "");
		}
		else
		{
			snprintf(line, sizeof(line), "h3 map variant: %s: \"%s\" (%s) is not used: %s: the map as it is", h3_cache_name(cache),
				variant->title, leaf, why);
		}
		log_once(line);
	}
	/* (HALO_H3_MAP_VARIANT_WRITE_X360: the variant written as an Xbox 360 file, once a map) */
	{
		char const *x360_path = getenv("HALO_H3_MAP_VARIANT_WRITE_X360");
		static char written_for[300];

		if (ok && x360_path && x360_path[0] && strcmp(written_for, base_key))
		{
			char why_not[200];

			snprintf(written_for, sizeof(written_for), "%s", base_key);
			char how_written[300], dropped_text[24];
			long dropped;

			if (x360_write(cache, scenario, variant, x360_path, why_not, sizeof(why_not), &dropped, how_written, sizeof(how_written)))
			{
				snprintf(dropped_text, sizeof(dropped_text), "%ld", dropped);
				platform_log("h3 map variant: %s: \"%s\" written as an Xbox 360 file: %s (%s%s)", h3_cache_name(cache), variant->title,
					x360_path, how_written, dropped ? "; objects of kinds the 360 map hasn't left out: " : "", dropped ? dropped_text : "");
			}
			else
				platform_log("h3 map variant: %s: \"%s\" not written as an Xbox 360 file: %s", h3_cache_name(cache), variant->title, why_not);
		}
	}
	for (b = 0; b < NUMBER_OF_H3MV_BLOCKS; b++)
	{
		free(blocks[b].elements);
		free(blocks[b].palette);
	}
	free(variant);
}

void h3_map_variant_cache_opened(
	struct h3_cache *cache,
	char const *maps_directory)
{
	char const *path;
	struct h3_cache_tag scenario_tag;
	boolean laid;

	if (!cache)
		return;
	variant_lay(cache, maps_directory);
	/* (a multiplayer map: what its placements - the variant's, when one was laid - say of the games they are for) */
	path = h3_cache_scenario_path(cache);
	if (!path || (!strstr(path, "\\multi\\") && !strstr(path, "\\dlc\\")) ||
		!h3_cache_tag_get(cache, h3_cache_find_tag(cache, 'scnr', path), &scenario_tag) || !scenario_tag.address)
	{
		return;
	}
	pthread_mutex_lock(&h3mv.lock);
	laid = h3mv.applied_file[0] && !strcasecmp(h3mv.applied_file_map, h3_cache_name(cache));
	snprintf(h3mv.opened_map, sizeof(h3mv.opened_map), "%s", h3_cache_name(cache));
	h3mv.opened_map_id = h3_cache_read32(cache, scenario_tag.address + H3MV_SCNR_MAP_ID);
	pthread_mutex_unlock(&h3mv.lock);
	h3_placement_rules_read(cache, scenario_tag.address, laid ? &h3mv_written[0][0] : NULL, laid ? h3mv_written_count : 0);
}

/* ---------- a layout exported for an Xbox 360 */

boolean h3_map_variant_export_x360(
	char const *layout,
	char const *path,
	char *why,
	size_t why_size,
	char *how,
	size_t how_size)
{
	char map[32], directory[900], name[256], file[900], reason[200];
	struct h3_cache *cache;
	struct h3_map_variant *variant;
	unsigned long scenario, map_id;
	long dropped = 0;
	boolean ok = FALSE;

	if (how && how_size)
		how[0] = 0;
	pthread_mutex_lock(&h3mv.lock);
	snprintf(map, sizeof(map), "%s", h3mv.folder_map);
	snprintf(directory, sizeof(directory), "%s", h3mv.maps_directory);
	pthread_mutex_unlock(&h3mv.lock);
	if (layout && layout[0])
		snprintf(name, sizeof(name), "%s", layout);
	else
		selected_get(name, sizeof(name));
	if (!map[0] || !directory[0])
	{
		snprintf(why, why_size, "no multiplayer map is loaded");
		return FALSE;
	}
	if (!name[0])
	{
		snprintf(why, why_size, "no layout was named and none is chosen");
		return FALSE;
	}
	if (!path || !path[0])
	{
		snprintf(why, why_size, "no file to write was named");
		return FALSE;
	}
	if (!(cache = h3_cache_open(directory, map, reason, sizeof(reason))))
	{
		snprintf(why, why_size, "%s.map doesn't open: %s", map, reason);
		return FALSE;
	}
	variant = malloc(sizeof(*variant));
	if (!variant)
		snprintf(why, why_size, "out of memory");
	else if (!(scenario = scenario_of(cache)))
		snprintf(why, why_size, "%s's scenario is not read", map);
	else if (map_id = h3_cache_read32(cache, scenario + H3MV_SCNR_MAP_ID),
		!variant_find(directory, name, map_id, variant, file, sizeof(file), reason, (long)sizeof(reason)))
	{
		snprintf(why, why_size, "\"%s\" %s", name, reason[0] ? reason : "is no layout of this map in the map variant folders");
	}
	else if (variant->x360 && !x360_resolve(cache, scenario, variant, reason, sizeof(reason), file, sizeof(file)))
		snprintf(why, why_size, "\"%s\" doesn't fit this map: %s", name, reason);
	else if (!x360_write(cache, scenario, variant, path, reason, sizeof(reason), &dropped, how, how_size))
		snprintf(why, why_size, "\"%s\" is not written: %s", name, reason);
	else
	{
		if (dropped && how && how_size)
		{
			size_t length = strlen(how);

			snprintf(how + length, how_size - length, "; %ld objects of kinds the 360 map hasn't left out", dropped);
		}
		platform_log("h3 map variant: %s: \"%s\" exported as an Xbox 360 file: %s (%s)", map, variant->title, path, how ? how : "");
		ok = TRUE;
	}
	if (!ok)
		platform_log("h3 map variant: %s: not exported: %s", map, why);
	free(variant);
	h3_cache_close(cache);
	return ok;
}

/* ---------- Forge's save */

/* (a new object's type and settings where no object of its kind says them: as the files' added objects mostly are,
by the palette - 1 vehicles, 2 weapons, 3 equipment, 4 scenery, 5 teleporters, 6 goals, 7 spawners) */
static unsigned char new_object_type(unsigned palette)
{
	switch (palette)
	{
	case 1: return 6;
	case 2: return 1;
	case 5: return 9;
	case 7: return 12;
	default: return 0;
	}
}

boolean h3_map_variant_save(
	char const *map_name,
	char const *path,
	char const *title,
	char const *author,
	struct h3_map_variant_edit const *edits,
	long edit_count,
	char *why,
	long why_size)
{
	struct h3_map_variant *variant = malloc(sizeof(*variant));
	static boolean positioned[H3_MAP_VARIANT_MAXIMUM_OBJECTS];
	static float position[H3_MAP_VARIANT_MAXIMUM_OBJECTS][3];
	static char quota_path[H3_MAP_VARIANT_MAXIMUM_QUOTAS][H3_MAP_VARIANT_PATH_SIZE];
	unsigned char *bytes = NULL;
	unsigned long size;
	long e, i, removed = 0, added = 0, unmatched = 0, unknown = 0;
	boolean have;
	FILE *file;

	why[0] = 0;
	if (!variant)
	{
		snprintf(why, (size_t)why_size, "no memory");
		return FALSE;
	}
	pthread_mutex_lock(&h3mv.lock);
	have = h3mv_base.have && map_name && !strncasecmp(h3mv_base.map, map_name, strlen(map_name)) && h3mv_base.map[strlen(map_name)] == '|';
	if (have)
	{
		*variant = h3mv_base.variant;
		memcpy(positioned, h3mv_base.positioned, sizeof(positioned));
		memcpy(position, h3mv_base.position, sizeof(position));
		memcpy(quota_path, h3mv_base.quota_path, sizeof(quota_path));
	}
	pthread_mutex_unlock(&h3mv.lock);
	if (!have)
	{
		snprintf(why, (size_t)why_size, "there is no map variant of %s in the map variant folders to make one from", map_name ? map_name : "the map");
		free(variant);
		return FALSE;
	}
	for (e = 0; e < edit_count; e++)
	{
		struct h3_map_variant_edit const *edit = &edits[e];

		if (edit->kind == _h3_map_variant_edit_removed)
		{
			/* (the nearest of the variant's objects there, within a cell's rounding and a placement's settling) */
			long nearest = NONE;
			float best = 0.3f * 0.3f;

			for (i = 0; i < variant->object_count; i++)
			{
				struct h3_map_variant_object const *o = &variant->objects[i];
				float d = 0.0f;
				int k;

				if (!o->exists || (o->flags & 0x20) || !positioned[i])
					continue;
				for (k = 0; k < 3; k++)
					d += (position[i][k] - edit->position[k]) * (position[i][k] - edit->position[k]);
				if (d < best)
				{
					best = d;
					nearest = i;
				}
			}
			if (nearest == NONE)
			{
				unmatched++;
				continue;
			}
			if (nearest < variant->scenario_count)
			{
				variant->objects[nearest].flags = (unsigned short)((variant->objects[nearest].flags | 0x20) & ~0x02u);
				variant->objects[nearest].placed = FALSE;
			}
			else
				memset(&variant->objects[nearest], 0, sizeof(variant->objects[nearest]));
			positioned[nearest] = FALSE;
			removed++;
		}
		else
		{
			long quota = NONE, slot, like = NONE;
			struct h3_map_variant_object *o;

			/* its kind: a quota of a Map Variant palette (1 to 7) for that tag first, else any */
			for (i = 0; i < variant->quota_count && quota == NONE; i++)
			{
				if ((variant->quotas[i].id >> 16) >= 1 && (variant->quotas[i].id >> 16) <= 7 && !strcasecmp(quota_path[i], edit->path))
					quota = i;
			}
			for (i = 0; i < variant->quota_count && quota == NONE; i++)
			{
				if (quota_path[i][0] && !strcasecmp(quota_path[i], edit->path))
					quota = i;
			}
			if (quota == NONE)
			{
				unknown++;
				continue;
			}
			for (slot = variant->scenario_count; slot < variant->object_count && variant->objects[slot].exists; slot++)
				;
			if (slot >= H3_MAP_VARIANT_MAXIMUM_OBJECTS)
			{
				snprintf(why, (size_t)why_size, "a map variant holds %d objects", H3_MAP_VARIANT_MAXIMUM_OBJECTS);
				free(variant);
				return FALSE;
			}
			if (slot >= variant->object_count)
				variant->object_count = slot + 1;
			/* (the settings of another placed object of its kind, where there is one) */
			for (i = 0; i < variant->object_count && like == NONE; i++)
			{
				if (i != slot && variant->objects[i].exists && variant->objects[i].placed && variant->objects[i].quota == quota)
					like = i;
			}
			o = &variant->objects[slot];
			memset(o, 0, sizeof(*o));
			if (like != NONE)
			{
				*o = variant->objects[like];
				o->has_parent = FALSE;
				o->parent = 0;
			}
			else
			{
				o->type = new_object_type((unsigned)(variant->quotas[quota].id >> 16));
				o->mp_flags = 0x0C;
				o->engines = 0x3FF;
			}
			o->exists = TRUE;
			o->flags = 0x03;
			o->quota = quota;
			o->team = edit->team;
			o->spawn_seconds = edit->spawn_seconds;
			/* (its symmetry: placed in symmetric games 0x04, in asymmetric ones 0x08, both for every game; a weapon's
			spare clips its shared number, as Halo 3's map variants keep them) */
			o->mp_flags = (unsigned char)((o->mp_flags & ~0x0C) | (edit->symmetry == 1 ? 0x04 : edit->symmetry == 2 ? 0x08 : 0x0C));
			if (edit->spare_clips >= 0 && edit->spare_clips <= 255)
				o->shared = (unsigned char)edit->spare_clips;
			h3_map_variant_object_place(variant, o, edit->position, edit->forward, edit->up);
			positioned[slot] = TRUE;
			memcpy(position[slot], o->position, sizeof(position[slot]));
			added++;
		}
	}
	/* each quota's count what is there, its maximum at least that; the spending each priced kind's maximum */
	for (i = 0; i < variant->quota_count; i++)
		variant->quotas[i].count = 0;
	for (i = 0; i < variant->object_count; i++)
	{
		struct h3_map_variant_object const *o = &variant->objects[i];

		if (o->exists && !(o->flags & 0x20) && o->quota >= 0 && o->quota < variant->quota_count && variant->quotas[o->quota].count < 255)
			variant->quotas[o->quota].count++;
	}
	variant->spent = 0.0f;
	for (i = 0; i < variant->quota_count; i++)
	{
		struct h3_map_variant_quota *q = &variant->quotas[i];

		if (q->maximum < q->count)
			q->maximum = q->count;
		if (q->price > 0.0f)
			variant->spent += q->price * (float)q->maximum;
	}
	/* (a variant whose maximums come to more than its budget - some official ones: what it holds, as Forge's meter
	counts it then) */
	if (variant->budget > 0.0f && variant->spent > variant->budget + 0.001f)
	{
		variant->spent = 0.0f;
		for (i = 0; i < variant->quota_count; i++)
		{
			if (variant->quotas[i].price > 0.0f)
				variant->spent += variant->quotas[i].price * (float)variant->quotas[i].count;
		}
	}
	/* the header: its title and author, the time; the rest the variant's own */
	memset(variant->header.title, 0, sizeof(variant->header.title));
	for (i = 0; title && title[i] && i < 15; i++)
		variant->header.title[i] = (unsigned char)title[i];
	snprintf(variant->title, sizeof(variant->title), "%.15s", title ? title : "");
	memset(variant->header.description, 0, sizeof(variant->header.description));
	memset(variant->header.author, 0, sizeof(variant->header.author));
	snprintf(variant->header.author, sizeof(variant->header.author), "%.15s", author && author[0] ? author : "Chupathingy");
	variant->header.owner = 0;
	variant->header.date = (unsigned long long)time(NULL);
	bytes = malloc(0x10000);
	size = bytes ? h3_map_variant_write(variant, bytes, 0x10000) : 0;
	if (!size)
	{
		snprintf(why, (size_t)why_size, "it is too large to write");
		free(bytes);
		free(variant);
		return FALSE;
	}
#ifdef _WIN32
	file = fopen(path, "wb");
#else
#pragma push_macro("fopen")
#undef fopen
	file = fopen(path, "wb");
#pragma pop_macro("fopen")
#endif
	if (!file || fwrite(bytes, 1, size, file) != size)
	{
		if (file)
			fclose(file);
		snprintf(why, (size_t)why_size, "the file could not be written");
		free(bytes);
		free(variant);
		return FALSE;
	}
	fclose(file);
	platform_log("h3 map variant: %s: \"%s\" saved as %s (%lu bytes): %ld of the map's objects removed, %ld added, $%.0f of $%.0f spent%s%s",
		map_name, variant->title, path, size, removed, added, variant->spent, variant->budget,
		unmatched ? "; a removed object matched none of the variant's" : "", unknown ? "; an added object's kind is none of the variant's" : "");
	if (unmatched || unknown)
		platform_log("h3 map variant: %s: %ld removed objects matched none of the variant's, %ld added objects' kinds are none of its quotas",
			map_name, unmatched, unknown);
	free(bytes);
	free(variant);
	return TRUE;
}
