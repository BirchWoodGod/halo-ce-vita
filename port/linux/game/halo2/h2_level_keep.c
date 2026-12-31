/*
H2_LEVEL_KEEP.C

A dedicated server's built levels kept for reuse (h2_level_keep.h).

A kept level is one file, <data root>/level-keep/<game>-<folder>-<name>.lvk:
a header (its format, its size, the key it was made under), the parts the
maker wrote (its tags, its header, its virtual file's ranges and bytes),
and the SHA-256 of all of it. It is written to a file of its own and
renamed over the old one, so a reader finds a whole file or the one before.
One that does not check whole (its size, its digest, its key) is passed
over and the level made again.

Where the folder cannot be written (or HALO_LEVEL_KEEP_DISK=0) the kept
levels are held in memory for the run instead, up to
HALO_LEVEL_KEEP_MEMORY_MB (256 unless set), the least recently used let go
first.
*/

/* ---------- headers */

/* (readlink and fsync are POSIX: strict C on Linux hides them without this) */
#if defined(__linux__) && !defined(_DEFAULT_SOURCE)
#define _DEFAULT_SOURCE
#endif

#include "h2_level_keep.h"
#include "content_sha256.h"
#include "h2_make_state.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#ifdef __linux__
#include <sys/types.h>
#include <unistd.h>
/* (unistd.h's, which strict C hides when the port's prefix headers came first) */
ssize_t readlink(char const *path, char *buffer, size_t size);
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#endif

/* (the C library's own heap and files: a kept level is the size of a
level's tags, and its files are the server's own, never the mode's
memory files - h2_memory_files.c) */
#undef malloc
#undef calloc
#undef realloc
#undef free
#undef fopen
#undef remove
#undef rename

/* ---------- constants */

enum
{
	KEEP_HEADER_SIZE = 64,
	KEEP_PART_HEADER_SIZE = 16,
	/* (a file's identity: its size, and this many bytes of each end, as a
	map's identity is read - halo2_mode_map_identity) */
	KEEP_FILE_SAMPLE = 0x10000,
	/* (a whole file's digest reads it this much at a time) */
	KEEP_DIGEST_BUFFER = 1 << 16
};

static unsigned char const keep_magic[8] = { 'C', 'H', 'L', 'V', 'K', 'E', 'E', 'P' };

/* ---------- private code: the record's words, little-endian on every machine */

static void put32(unsigned char *at, unsigned long value)
{
	at[0] = (unsigned char)value;
	at[1] = (unsigned char)(value >> 8);
	at[2] = (unsigned char)(value >> 16);
	at[3] = (unsigned char)(value >> 24);
}

static void put64(unsigned char *at, unsigned long long value)
{
	put32(at, (unsigned long)(value & 0xFFFFFFFFUL));
	put32(at + 4, (unsigned long)(value >> 32));
}

static unsigned long get32(unsigned char const *at)
{
	return (unsigned long)at[0] | (unsigned long)at[1] << 8 | (unsigned long)at[2] << 16 | (unsigned long)at[3] << 24;
}

static unsigned long long get64(unsigned char const *at)
{
	return (unsigned long long)get32(at) | (unsigned long long)get32(at + 4) << 32;
}

static void key_add_word(struct content_sha256 *context, unsigned long long value)
{
	unsigned char bytes[8];

	put64(bytes, value);
	content_sha256_add(context, bytes, sizeof(bytes));
}

static void key_add_text(struct content_sha256 *context, char const *text)
{
	size_t length = text ? strlen(text) : 0;

	key_add_word(context, length);
	if (length)
		content_sha256_add(context, text, length);
}

/* ---------- public code: the key and the record (no file, no game: tools/test_level_keep.py) */

void h2_level_keep_key(struct h2_level_keep_inputs const *inputs, unsigned char key[H2_LEVEL_KEEP_KEY_SIZE])
{
	struct content_sha256 context;
	int i;

	content_sha256_begin(&context);
	key_add_text(&context, "chupathingy level keep");
	key_add_word(&context, H2_LEVEL_KEEP_FORMAT);
	key_add_word(&context, (unsigned long long)inputs->game);
	key_add_text(&context, inputs->name);
	key_add_word(&context, inputs->room);
	key_add_word(&context, inputs->link);
	key_add_word(&context, (unsigned long long)inputs->word_count);
	for (i = 0; i < inputs->word_count && i < H2_LEVEL_KEEP_WORDS_MAXIMUM; i++)
		key_add_word(&context, inputs->words[i]);
	key_add_word(&context, (unsigned long long)inputs->file_count);
	for (i = 0; i < inputs->file_count && i < H2_LEVEL_KEEP_FILES_MAXIMUM; i++)
	{
		key_add_text(&context, inputs->file_names[i]);
		content_sha256_add(&context, inputs->files[i], H2_LEVEL_KEEP_KEY_SIZE);
	}
	content_sha256_add(&context, inputs->kit, H2_LEVEL_KEEP_KEY_SIZE);
	content_sha256_add(&context, inputs->build, H2_LEVEL_KEEP_KEY_SIZE);
	content_sha256_add(&context, inputs->settings, H2_LEVEL_KEEP_KEY_SIZE);
	content_sha256_end(&context, key);
}

int h2_level_keep_record_check(unsigned char const *bytes, unsigned long long size,
	unsigned char const key[H2_LEVEL_KEEP_KEY_SIZE])
{
	unsigned char digest[CONTENT_SHA256_SIZE];
	unsigned long long at, parts, k;

	if (!bytes || size < KEEP_HEADER_SIZE + CONTENT_SHA256_SIZE || memcmp(bytes, keep_magic, sizeof(keep_magic)) ||
		get32(bytes + 8) != H2_LEVEL_KEEP_FORMAT || get64(bytes + 16) != size ||
		memcmp(bytes + 24, key, H2_LEVEL_KEEP_KEY_SIZE))
	{
		return 0;
	}
	content_sha256(bytes, (size_t)(size - CONTENT_SHA256_SIZE), digest);
	if (memcmp(digest, bytes + size - CONTENT_SHA256_SIZE, CONTENT_SHA256_SIZE))
		return 0;
	/* (and its parts end where its digest begins) */
	parts = get32(bytes + 12);
	for (at = KEEP_HEADER_SIZE, k = 0; k < parts; k++)
	{
		unsigned long long length;

		if (at + KEEP_PART_HEADER_SIZE > size - CONTENT_SHA256_SIZE)
			return 0;
		length = get64(bytes + at + 8);
		if (length > size - CONTENT_SHA256_SIZE - at - KEEP_PART_HEADER_SIZE)
			return 0;
		at += KEEP_PART_HEADER_SIZE + ((length + 7) & ~7ULL);
	}
	return at == size - CONTENT_SHA256_SIZE;
}

static int writer_room(struct h2_level_keep_writer *writer, unsigned long long size)
{
	unsigned long long wanted = writer->size + size;

	if (writer->failed)
		return 0;
	if (wanted > writer->capacity)
	{
		unsigned long long capacity = writer->capacity ? writer->capacity : (1ULL << 20);
		unsigned char *grown;

		while (capacity < wanted)
			capacity *= 2;
		grown = (unsigned char *)realloc(writer->bytes, (size_t)capacity);
		if (!grown)
		{
			writer->failed = 1;
			return 0;
		}
		writer->bytes = grown;
		writer->capacity = capacity;
	}
	return 1;
}

static int writer_begin(struct h2_level_keep_writer *writer)
{
	memset(writer, 0, sizeof(*writer));
	if (!writer_room(writer, KEEP_HEADER_SIZE))
		return 0;
	memset(writer->bytes, 0, KEEP_HEADER_SIZE);
	writer->size = KEEP_HEADER_SIZE;
	return 1;
}

int h2_level_keep_part_open(struct h2_level_keep_writer *writer, unsigned long id)
{
	if (writer->part_start || !writer_room(writer, KEEP_PART_HEADER_SIZE))
	{
		writer->failed = 1;
		return 0;
	}
	writer->part_start = writer->size;
	put32(writer->bytes + writer->size, id);
	put32(writer->bytes + writer->size + 4, 0);
	put64(writer->bytes + writer->size + 8, 0);
	writer->size += KEEP_PART_HEADER_SIZE;
	return 1;
}

int h2_level_keep_part_add(struct h2_level_keep_writer *writer, void const *data, unsigned long long size)
{
	if (!writer->part_start || !writer_room(writer, size))
	{
		writer->failed = 1;
		return 0;
	}
	if (size)
	{
		if (data)
			memcpy(writer->bytes + writer->size, data, (size_t)size);
		else
			memset(writer->bytes + writer->size, 0, (size_t)size);
	}
	writer->size += size;
	return 1;
}

int h2_level_keep_part_close(struct h2_level_keep_writer *writer)
{
	unsigned long long length, padding;

	if (!writer->part_start || writer->failed)
	{
		writer->failed = 1;
		return 0;
	}
	length = writer->size - writer->part_start - KEEP_PART_HEADER_SIZE;
	padding = ((length + 7) & ~7ULL) - length;
	put64(writer->bytes + writer->part_start + 8, length);
	put32(writer->bytes + 12, get32(writer->bytes + 12) + 1);
	writer->part_start = 0;
	if (!writer_room(writer, padding))
		return 0;
	memset(writer->bytes + writer->size, 0, (size_t)padding);
	writer->size += padding;
	return 1;
}

int h2_level_keep_part(struct h2_level_keep_writer *writer, unsigned long id, void const *data, unsigned long long size)
{
	return h2_level_keep_part_open(writer, id) && h2_level_keep_part_add(writer, data, size) &&
		h2_level_keep_part_close(writer);
}

static int writer_end(struct h2_level_keep_writer *writer, unsigned char const key[H2_LEVEL_KEEP_KEY_SIZE])
{
	if (writer->failed || writer->part_start || !writer_room(writer, CONTENT_SHA256_SIZE))
		return 0;
	memcpy(writer->bytes, keep_magic, sizeof(keep_magic));
	put32(writer->bytes + 8, H2_LEVEL_KEEP_FORMAT);
	put64(writer->bytes + 16, writer->size + CONTENT_SHA256_SIZE);
	memcpy(writer->bytes + 24, key, H2_LEVEL_KEEP_KEY_SIZE);
	content_sha256(writer->bytes, (size_t)writer->size, writer->bytes + writer->size);
	writer->size += CONTENT_SHA256_SIZE;
	return 1;
}

void const *h2_level_keep_part_find(struct h2_level_keep_reader const *reader, unsigned long id, unsigned long long *size)
{
	unsigned long long at, parts, k;

	*size = 0;
	if (!reader->bytes || reader->size < KEEP_HEADER_SIZE + CONTENT_SHA256_SIZE)
		return NULL;
	parts = get32(reader->bytes + 12);
	for (at = KEEP_HEADER_SIZE, k = 0; k < parts && at + KEEP_PART_HEADER_SIZE <= reader->size - CONTENT_SHA256_SIZE; k++)
	{
		unsigned long long length = get64(reader->bytes + at + 8);

		if (get32(reader->bytes + at) == id)
		{
			*size = length;
			return reader->bytes + at + KEEP_PART_HEADER_SIZE;
		}
		at += KEEP_PART_HEADER_SIZE + ((length + 7) & ~7ULL);
	}
	return NULL;
}

#ifndef H2_LEVEL_KEEP_RECORD_ONLY
/* ---------- private code: the game's side (a dedicated server's) */

#include <errno.h>
#include <time.h>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
/* (unistd.h's, which _ANSI_SOURCE hides on macOS) */
int fsync(int descriptor);
#endif

void platform_log(char const *format, ...);
char const *platform_data_root(void);
char const *build_identity(void);
int h2_map_source_headless(void);
int h2_level_kit_ready(void);
FILE *h2_files_fopen(char const *path, char const *mode);
unsigned long long vita_host_time_us(void);
#ifndef _WIN32
extern char **environ;
#else
#define environ _environ
extern char **_environ;
#endif

/* (a kept level held in memory: no folder to write it to) */
struct memory_record
{
	struct memory_record *next;
	int game;
	char name[64];
	char folder[16];
	unsigned char *bytes;
	unsigned long long size;
	unsigned long long used;
};

static struct
{
	int on;                         /* -1: not known yet */
	int disk;                       /* -1: not known; 0 the folder cannot be written */
	char folder[600];
	unsigned char build[H2_LEVEL_KEEP_KEY_SIZE];
	int build_known;
	unsigned char settings[H2_LEVEL_KEEP_KEY_SIZE];
	int settings_known;
	unsigned long long kit_size;
	unsigned char kit[H2_LEVEL_KEEP_KEY_SIZE];
	int kit_known;
	struct memory_record *memory;
	unsigned long long memory_bytes, memory_budget, serial;
	/* (the last take's key: the put after a miss uses it) */
	unsigned char key[H2_LEVEL_KEEP_KEY_SIZE];
	char key_name[64];
	int key_game;
	unsigned long key_room;
	int key_known;
	char key_folder[16];
	/* (the key's inputs, a word each: what moved, when a kept level is not used) */
	char key_parts[192];
} keep = { -1, -1 };

/* ---------- the make's state outside the tag cache (h2_make_state.h) */

#define MAKE_STATE_MOST 256

static struct
{
	void *block;
	unsigned long size;
	char const *name;
} make_state[MAKE_STATE_MOST];
static int make_state_count, make_state_broken;

void h2_make_state_register(void *block, unsigned long size, char const *name)
{
	int k;

	for (k = 0; k < make_state_count; k++)
		if (!strcmp(make_state[k].name, name))
			make_state_broken = 1;
	if (make_state_count >= MAKE_STATE_MOST || !block || !size || strlen(name) > 200)
	{
		make_state_broken = 1;
		return;
	}
	make_state[make_state_count].block = block;
	make_state[make_state_count].size = size;
	make_state[make_state_count].name = name;
	make_state_count++;
}

/* (the key's) the blocks' names and sizes: a block added, taken away or
grown, and no kept level of before is used */
static void make_state_digest(unsigned char digest[H2_LEVEL_KEEP_KEY_SIZE])
{
	struct content_sha256 context;
	int k;

	content_sha256_begin(&context);
	key_add_word(&context, (unsigned long long)make_state_count);
	for (k = 0; k < make_state_count; k++)
	{
		key_add_text(&context, make_state[k].name);
		key_add_word(&context, make_state[k].size);
	}
	content_sha256_end(&context, digest);
}

/* part 'mkst': each block's name (its length, then its bytes), its size and its bytes, padded to 8 */
static int make_state_save(struct h2_level_keep_writer *writer)
{
	static unsigned char const zeros[8];
	int k;

	if (!h2_level_keep_part_open(writer, H2_LEVEL_KEEP_PART('m', 'k', 's', 't')))
		return 0;
	for (k = 0; k < make_state_count; k++)
	{
		unsigned char head[16];
		unsigned long length = (unsigned long)strlen(make_state[k].name);

		put32(head, length);
		put32(head + 4, 0);
		put64(head + 8, make_state[k].size);
		if (!h2_level_keep_part_add(writer, head, sizeof(head)) ||
			!h2_level_keep_part_add(writer, make_state[k].name, length) ||
			!h2_level_keep_part_add(writer, zeros, (8 - (length & 7)) & 7) ||
			!h2_level_keep_part_add(writer, make_state[k].block, make_state[k].size) ||
			!h2_level_keep_part_add(writer, zeros, (8 - (make_state[k].size & 7)) & 7))
		{
			return 0;
		}
	}
	return h2_level_keep_part_close(writer);
}

/* each block's bytes in the kept level, in the registry's order: NULL if the
kept level does not have every block, at its size */
static int make_state_find(struct h2_level_keep_reader const *reader, unsigned char const **found)
{
	unsigned long long size, at = 0;
	unsigned char const *part = (unsigned char const *)h2_level_keep_part_find(reader, H2_LEVEL_KEEP_PART('m', 'k', 's', 't'),
		&size);
	int k;

	if (!part)
		return 0;
	for (k = 0; k < make_state_count; k++)
	{
		unsigned long length;
		unsigned long long block;

		if (at + 16 > size)
			return 0;
		length = get32(part + at);
		block = get64(part + at + 8);
		at += 16;
		if (at + length > size || length != strlen(make_state[k].name) || memcmp(part + at, make_state[k].name, length) ||
			block != make_state[k].size)
		{
			return 0;
		}
		at += (length + 7) & ~7UL;
		if (at + block > size)
			return 0;
		found[k] = part + at;
		at += (block + 7) & ~7ULL;
	}
	return at == size;
}

int h2_level_keep_on(void)
{
	if (keep.on < 0)
	{
		char const *setting = getenv("HALO_LEVEL_KEEP");

		keep.on = h2_map_source_headless() && !(setting && !atoi(setting)) && !make_state_broken;
		if (h2_map_source_headless())
			platform_log("level keep: %s (%d blocks of the make's state)", keep.on ?
				"a dedicated server: each level is made once and kept" : make_state_broken ?
				"off: the make's state registry is full or has a name twice (h2_make_state.h)" :
				"off (HALO_LEVEL_KEEP=0): each level is made at every load", make_state_count);
	}
	return keep.on;
}

/* a file's digest: its size and its ends; zeros if there is no such file */
static void file_digest(char const *path, unsigned char digest[H2_LEVEL_KEEP_KEY_SIZE])
{
#if defined(HALO_VITA)
	/* (the Vita keeps no levels - a dedicated server's -: the sample made when asked, not 64 KB of its static memory) */
	unsigned char *sample;
#else
	static unsigned char sample[KEEP_FILE_SAMPLE];
#endif
	struct content_sha256 context;
	FILE *file = h2_files_fopen(path, "rb");
	long long size;
	size_t got;

	memset(digest, 0, H2_LEVEL_KEEP_KEY_SIZE);
	if (!file)
		return;
#if defined(HALO_VITA)
	if (!(sample = malloc(KEEP_FILE_SAMPLE)))
	{
		fclose(file);
		return;
	}
#endif
	content_sha256_begin(&context);
	fseek(file, 0, SEEK_END);
	size = (long long)ftell(file);
	key_add_word(&context, (unsigned long long)size);
	fseek(file, 0, SEEK_SET);
	got = fread(sample, 1, KEEP_FILE_SAMPLE, file);
	content_sha256_add(&context, sample, got);
	if (size > (long long)KEEP_FILE_SAMPLE)
	{
		fseek(file, -(long)KEEP_FILE_SAMPLE, SEEK_END);
		got = fread(sample, 1, KEEP_FILE_SAMPLE, file);
		content_sha256_add(&context, sample, got);
	}
	fclose(file);
#if defined(HALO_VITA)
	free(sample);
#endif
	content_sha256_end(&context, digest);
}

/* a whole file's digest (the kit pack, the executable); FALSE if it cannot be read */
static int whole_digest(FILE *file, unsigned char digest[H2_LEVEL_KEEP_KEY_SIZE], unsigned long long *size)
{
#if defined(HALO_VITA)
	/* (made when asked, as file_digest's sample) */
	unsigned char *buffer;
#else
	static unsigned char buffer[KEEP_DIGEST_BUFFER];
#endif
	struct content_sha256 context;
	size_t got;

	*size = 0;
	if (!file)
		return 0;
#if defined(HALO_VITA)
	if (!(buffer = malloc(KEEP_DIGEST_BUFFER)))
		return 0;
#endif
	content_sha256_begin(&context);
	while ((got = fread(buffer, 1, KEEP_DIGEST_BUFFER, file)) > 0)
	{
		content_sha256_add(&context, buffer, got);
		*size += got;
	}
#if defined(HALO_VITA)
	free(buffer);
#endif
	content_sha256_end(&context, digest);
	return 1;
}

/* this game's build: its executable whole where it can be read, else its identity */
static void build_digest(unsigned char digest[H2_LEVEL_KEEP_KEY_SIZE])
{
	if (!keep.build_known)
	{
		unsigned long long size = 0;
		int done = 0;
#ifdef __linux__
		FILE *file = fopen("/proc/self/exe", "rb");

		done = whole_digest(file, keep.build, &size);
		if (file)
			fclose(file);
#endif
		if (!done)
		{
			char text[400];

			snprintf(text, sizeof(text), "%s %s %s", build_identity(), __DATE__, __TIME__);
			content_sha256(text, strlen(text), keep.build);
		}
		keep.build_known = 1;
	}
	memcpy(digest, keep.build, H2_LEVEL_KEEP_KEY_SIZE);
}

static int setting_compare(void const *a, void const *b)
{
	return strcmp(*(char const *const *)a, *(char const *const *)b);
}

/* (the makers' settings: the environment's HALO_H2_..., HALO_H3_... and the
others the makers read, in order) */
static int setting_is_makers(char const *entry)
{
	static char const *const prefixes[] = { "HALO_H2_", "HALO_H3_", "HALO_H3X_", "HALO_ODST_", "HALO_ASSAULT_",
		"HALO_SCENE_", "HALO_INFLATE_", "HALO_TEST_", "HALO_MT_", "HALO_TAG_" };
	size_t k;

	for (k = 0; k < sizeof(prefixes) / sizeof(prefixes[0]); k++)
		if (!strncmp(entry, prefixes[k], strlen(prefixes[k])))
			return 1;
	return 0;
}

static void settings_digest(unsigned char digest[H2_LEVEL_KEEP_KEY_SIZE])
{
	if (!keep.settings_known)
	{
		struct content_sha256 context;
		char const **list = NULL;
		long count = 0, room = 0, k;

		for (k = 0; environ && environ[k]; k++)
		{
			if (!setting_is_makers(environ[k]))
				continue;
			if (count == room)
			{
				char const **grown = (char const **)realloc((void *)list, (size_t)(room = room ? 2 * room : 64) * sizeof(*list));

				if (!grown)
					break;
				list = grown;
			}
			list[count++] = environ[k];
		}
		if (count)
			qsort((void *)list, (size_t)count, sizeof(*list), setting_compare);
		content_sha256_begin(&context);
		for (k = 0; k < count; k++)
			key_add_text(&context, list[k]);
		content_sha256_end(&context, keep.settings);
		free((void *)list);
		keep.settings_known = 1;
	}
	memcpy(digest, keep.settings, H2_LEVEL_KEEP_KEY_SIZE);
}

/* the kit pack's digest (h2kit.pack, made at the first start from the Halo map):
a kept level reads its data from there */
static void kit_digest(unsigned char digest[H2_LEVEL_KEEP_KEY_SIZE])
{
	FILE *file = h2_files_fopen("z:\\halo2\\h2kit.pack", "rb");
	unsigned long long size = 0;

	memset(digest, 0, H2_LEVEL_KEEP_KEY_SIZE);
	/* (the first level of a run: the kit made now, as that level's make would
	make it - or a restarted server's first level would never match) */
	if (!file && h2_level_kit_ready())
		file = h2_files_fopen("z:\\halo2\\h2kit.pack", "rb");
	if (!file)
		return;
	fseek(file, 0, SEEK_END);
	size = (unsigned long long)ftell(file);
	if (!keep.kit_known || size != keep.kit_size)
	{
		fseek(file, 0, SEEK_SET);
		keep.kit_known = whole_digest(file, keep.kit, &keep.kit_size);
	}
	fclose(file);
	if (keep.kit_known)
		memcpy(digest, keep.kit, H2_LEVEL_KEEP_KEY_SIZE);
}

/* the key of the level name as it would be made now; FALSE if it cannot be known */
static int key_now(int game, char const *name, unsigned char const *tags, unsigned long room,
	unsigned char key[H2_LEVEL_KEEP_KEY_SIZE], char *folder_word, unsigned long folder_word_size)
{
	static char const *const files[] = { "shared.map", "single_player_shared.map", "campaign.map", "mainmenu.map",
		"textures.dat", "sounds_neutral.dat", "sounds_remastered.dat", "sounds_en.dat", "sounds_sp.dat" };
	struct h2_level_keep_inputs inputs;
	char maps_directory[512], path[600];
	size_t k;
	int words;

	memset(&inputs, 0, sizeof(inputs));
	words = game == 3 ? h3_level_direct_keep_inputs(name, tags, maps_directory, sizeof(maps_directory), &inputs.link, inputs.words,
		H2_LEVEL_KEEP_WORDS_MAXIMUM) :
		h2_level_direct_keep_inputs(name, tags, maps_directory, sizeof(maps_directory), &inputs.link, inputs.words,
		H2_LEVEL_KEEP_WORDS_MAXIMUM);
	if (words <= 0 || strlen(name) >= sizeof(inputs.name))
		return 0;
	inputs.game = game;
	for (k = 0; name[k]; k++)
		inputs.name[k] = (char)(name[k] >= 'A' && name[k] <= 'Z' ? name[k] - 'A' + 'a' : name[k]);
	inputs.room = room;
	inputs.word_count = words;
	snprintf(inputs.file_names[0], sizeof(inputs.file_names[0]), "the map");
	snprintf(path, sizeof(path), "%s%s.map", maps_directory, name);
	file_digest(path, inputs.files[0]);
	/* (no map: nothing to key) */
	{
		static unsigned char const none[H2_LEVEL_KEEP_KEY_SIZE];

		if (!memcmp(inputs.files[0], none, sizeof(none)))
			return 0;
	}
	inputs.file_count = 1;
	for (k = 0; k < sizeof(files) / sizeof(files[0]) && inputs.file_count < H2_LEVEL_KEEP_FILES_MAXIMUM; k++)
	{
		snprintf(inputs.file_names[inputs.file_count], sizeof(inputs.file_names[0]), "%s", files[k]);
		snprintf(path, sizeof(path), "%s%s", maps_directory, files[k]);
		file_digest(path, inputs.files[inputs.file_count]);
		inputs.file_count++;
	}
	if (inputs.file_count < H2_LEVEL_KEEP_FILES_MAXIMUM)
	{
		snprintf(inputs.file_names[inputs.file_count], sizeof(inputs.file_names[0]), "the make's state");
		make_state_digest(inputs.files[inputs.file_count]);
		inputs.file_count++;
	}
	kit_digest(inputs.kit);
	build_digest(inputs.build);
	settings_digest(inputs.settings);
	h2_level_keep_key(&inputs, key);
	{
		unsigned char words_digest[CONTENT_SHA256_SIZE], files_digest[CONTENT_SHA256_SIZE];

		content_sha256(inputs.words, sizeof(inputs.words[0]) * (size_t)inputs.word_count, words_digest);
		content_sha256(inputs.files[1], sizeof(inputs.files[0]) * (size_t)(inputs.file_count - 1), files_digest);
		snprintf(keep.key_parts, sizeof(keep.key_parts),
			"map %02x%02x%02x%02x, shared files %02x%02x%02x%02x, versions %02x%02x%02x%02x, kit %02x%02x%02x%02x, "
			"build %02x%02x%02x%02x, settings %02x%02x%02x%02x, room %lx, link %llx",
			inputs.files[0][0], inputs.files[0][1], inputs.files[0][2], inputs.files[0][3],
			files_digest[0], files_digest[1], files_digest[2], files_digest[3],
			words_digest[0], words_digest[1], words_digest[2], words_digest[3],
			inputs.kit[0], inputs.kit[1], inputs.kit[2], inputs.kit[3],
			inputs.build[0], inputs.build[1], inputs.build[2], inputs.build[3],
			inputs.settings[0], inputs.settings[1], inputs.settings[2], inputs.settings[3], inputs.room, inputs.link);
	}
	/* (the maps folder's word in the file's name: the Xbox's and MCC's levels of one name apart) */
	{
		unsigned char folder_digest[CONTENT_SHA256_SIZE];

		content_sha256(maps_directory, strlen(maps_directory), folder_digest);
		snprintf(folder_word, folder_word_size, "%02x%02x%02x%02x", folder_digest[0], folder_digest[1], folder_digest[2],
			folder_digest[3]);
	}
	return 1;
}

/* the folder kept levels are written to, made if need be; FALSE if there is none */
static int disk_folder(void)
{
	if (keep.disk < 0)
	{
		char const *setting = getenv("HALO_LEVEL_KEEP_DISK");
		char const *root = platform_data_root();
		char probe[700];
		FILE *file;

		keep.disk = 0;
		if (!(setting && !atoi(setting)) && root && root[0])
		{
			snprintf(keep.folder, sizeof(keep.folder), "%s/level-keep", root);
#ifdef _WIN32
			{
				int _mkdir(char const *path);

				_mkdir(keep.folder);
			}
#else
			mkdir(keep.folder, 0755);
#endif
			snprintf(probe, sizeof(probe), "%s/.probe", keep.folder);
			file = fopen(probe, "wb");
			if (file)
			{
				fclose(file);
				remove(probe);
				keep.disk = 1;
			}
		}
		{
			char const *budget = getenv("HALO_LEVEL_KEEP_MEMORY_MB");

			keep.memory_budget = (unsigned long long)(budget ? atol(budget) : 256) << 20;
		}
		if (keep.disk)
			platform_log("level keep: kept levels in %s", keep.folder);
		else
			platform_log("level keep: no folder to keep levels in%s: kept in memory for the run (%llu MB at most)",
				setting && !atoi(setting) ? " (HALO_LEVEL_KEEP_DISK=0)" : "", keep.memory_budget >> 20);
	}
	return keep.disk;
}

static void record_path(char *path, unsigned long size, int game, char const *folder_word, char const *name)
{
	snprintf(path, size, "%s/halo%d-%s-%s.lvk", keep.folder, game, folder_word, name);
}

/* a kept level's file read whole; NULL if there is none */
static unsigned char *disk_read(char const *path, unsigned long long *size)
{
	FILE *file = fopen(path, "rb");
	unsigned char *bytes;
	long long length;

	*size = 0;
	if (!file)
		return NULL;
	fseek(file, 0, SEEK_END);
	length = (long long)ftell(file);
	fseek(file, 0, SEEK_SET);
	bytes = length > 0 ? (unsigned char *)malloc((size_t)length) : NULL;
	if (bytes && fread(bytes, 1, (size_t)length, file) != (size_t)length)
	{
		free(bytes);
		bytes = NULL;
	}
	fclose(file);
	if (bytes)
		*size = (unsigned long long)length;
	return bytes;
}

/* written to a file of its own, then renamed over the kept one: a reader finds a whole file */
static int disk_write(char const *path, unsigned char const *bytes, unsigned long long size)
{
	char temporary[720];
	FILE *file;
	int ok;

#ifdef _WIN32
	snprintf(temporary, sizeof(temporary), "%s.part", path);
#else
	snprintf(temporary, sizeof(temporary), "%s.%ld.part", path, (long)getpid());
#endif
	file = fopen(temporary, "wb");
	if (!file)
		return 0;
	ok = fwrite(bytes, 1, (size_t)size, file) == (size_t)size;
	ok = fflush(file) == 0 && ok;
#ifndef _WIN32
	ok = ok && fsync(fileno(file)) == 0;
#endif
	ok = fclose(file) == 0 && ok;
#ifdef _WIN32
	if (ok)
		remove(path);
#endif
	if (ok && rename(temporary, path) != 0)
		ok = 0;
	if (!ok)
		remove(temporary);
	return ok;
}

static struct memory_record *memory_find(int game, char const *folder_word, char const *name)
{
	struct memory_record *record;

	for (record = keep.memory; record; record = record->next)
		if (record->game == game && !strcmp(record->folder, folder_word) && !strcmp(record->name, name))
			return record;
	return NULL;
}

static void memory_forget(struct memory_record *gone)
{
	struct memory_record **at;

	for (at = &keep.memory; *at; at = &(*at)->next)
	{
		if (*at == gone)
		{
			*at = gone->next;
			keep.memory_bytes -= gone->size;
			free(gone->bytes);
			free(gone);
			return;
		}
	}
}

/* (no folder) the level kept in memory, the least recently used let go past the budget */
static void memory_keep(int game, char const *folder_word, char const *name, unsigned char *bytes, unsigned long long size)
{
	struct memory_record *record = memory_find(game, folder_word, name);

	if (record)
		memory_forget(record);
	if (size > keep.memory_budget)
	{
		platform_log("level keep: %s (%llu KB) is past the memory's %llu MB: not kept", name, size >> 10, keep.memory_budget >> 20);
		free(bytes);
		return;
	}
	while (keep.memory && keep.memory_bytes + size > keep.memory_budget)
	{
		struct memory_record *oldest = keep.memory, *each;

		for (each = keep.memory; each; each = each->next)
			if (each->used < oldest->used)
				oldest = each;
		platform_log("level keep: %s let go from memory (%llu KB)", oldest->name, oldest->size >> 10);
		memory_forget(oldest);
	}
	record = (struct memory_record *)calloc(1, sizeof(*record));
	if (!record)
	{
		free(bytes);
		return;
	}
	record->game = game;
	snprintf(record->name, sizeof(record->name), "%s", name);
	snprintf(record->folder, sizeof(record->folder), "%s", folder_word);
	record->bytes = bytes;
	record->size = size;
	record->used = ++keep.serial;
	record->next = keep.memory;
	keep.memory = record;
	keep.memory_bytes += size;
}

static void key_text(unsigned char const key[H2_LEVEL_KEEP_KEY_SIZE], char text[17])
{
	int i;

	for (i = 0; i < 8; i++)
		snprintf(text + 2 * i, 3, "%02x", key[i]);
}

/* ---------- public code: the game's side */

int h2_level_keep_take(int game, char const *name, unsigned char *tags, unsigned long room, void *header)
{
	unsigned long long started = vita_host_time_us(), size = 0;
	clock_t cpu = clock();
	struct h2_level_keep_reader reader;
	struct memory_record *record = NULL;
	unsigned char *bytes = NULL;
	char path[700], folder_word[16], key_word[17];
	int ok;

	keep.key_known = 0;
	if (!h2_level_keep_on() || !name || !name[0])
		return 0;
	if (!key_now(game, name, tags, room, keep.key, folder_word, sizeof(folder_word)))
	{
		platform_log("level keep: %s: what it is made from cannot be known: made, not kept", name);
		return 0;
	}
	keep.key_known = 1;
	keep.key_game = game;
	keep.key_room = room;
	snprintf(keep.key_name, sizeof(keep.key_name), "%s", name);
	snprintf(keep.key_folder, sizeof(keep.key_folder), "%s", folder_word);
	key_text(keep.key, key_word);
	if (disk_folder())
	{
		record_path(path, sizeof(path), game, folder_word, name);
		bytes = disk_read(path, &size);
	}
	else if ((record = memory_find(game, folder_word, name)) != NULL)
	{
		bytes = record->bytes;
		size = record->size;
	}
	if (!bytes)
	{
		platform_log("level keep: %s: none kept (key %s: %s): made", name, key_word, keep.key_parts);
		return 0;
	}
	if (!h2_level_keep_record_check(bytes, size, keep.key))
	{
		platform_log("level keep: %s: the kept level is %s (%llu KB; the key now %s): made again", name,
			size >= KEEP_HEADER_SIZE && !memcmp(bytes, keep_magic, sizeof(keep_magic)) && get64(bytes + 16) == size &&
			memcmp(bytes + 24, keep.key, H2_LEVEL_KEEP_KEY_SIZE) ? "another build's or another map's" : "damaged or cut short",
			size >> 10, keep.key_parts);
		if (record)
			memory_forget(record);
		else
			free(bytes);
		return 0;
	}
	reader.bytes = bytes;
	reader.size = size;
	{
		static unsigned char const *state[MAKE_STATE_MOST];
		int k;

		ok = make_state_find(&reader, state);
		if (!ok)
			platform_log("level keep: %s: the kept level lacks some of the make's state: made", name);
		/* (the make's state outside the tag cache, as the make left it - first:
		the load commits what the make staged, as the make's end does. A load
		that fails is followed by a make, which stages it all again) */
		for (k = 0; ok && k < make_state_count; k++)
			memcpy(make_state[k].block, state[k], make_state[k].size);
		ok = ok && (game == 3 ? h3_level_direct_keep_load(&reader, name, tags, room, header) :
			h2_level_direct_keep_load(&reader, name, tags, room, header));
		/* (the vehicles' damage sections the last make defined let go: each is
		read from the level's tags as its vehicle is first seen - the second
		string of its "<name> physics" list, as for a level read back from its
		cached file: h2_vehicle_damage.c) */
		if (ok)
		{
			void h2_vehicle_damage_definitions_clear(void);

			h2_vehicle_damage_definitions_clear();
		}
	}
	if (record)
		record->used = ++keep.serial;
	else
		free(bytes);
	if (!ok)
	{
		platform_log("level keep: %s: the kept level could not be put in place: made", name);
		return 0;
	}
	platform_log("level keep: %s: the kept level used (key %s, %llu KB): in place in %.0f ms (%.0f ms of processor time)", name,
		key_word, size >> 10, (vita_host_time_us() - started) / 1000.0, (double)(clock() - cpu) * 1000.0 / CLOCKS_PER_SEC);
	return 1;
}

void h2_level_keep_put(int game, char const *name, unsigned char const *tags, unsigned long room, void const *header,
	unsigned long written)
{
	unsigned long long started = vita_host_time_us();
	struct h2_level_keep_writer writer;
	char path[700], key_word[17];
	int saved;

	if (!h2_level_keep_on() || !keep.key_known || keep.key_game != game || keep.key_room != room || !name ||
		strcmp(keep.key_name, name))
	{
		return;
	}
	keep.key_known = 0;
	/* (the key again, now the make is done: what it made on the way - the
	kit, at a run's first level - is as the next take will find it) */
	if (!key_now(game, name, tags, room, keep.key, keep.key_folder, sizeof(keep.key_folder)))
		return;
	if (!writer_begin(&writer))
		return;
	h2_level_keep_part(&writer, H2_LEVEL_KEEP_PART('h', 'e', 'a', 'd'), header, 0x800);
	saved = game == 3 ? h3_level_direct_keep_save(&writer, tags, written) : h2_level_direct_keep_save(&writer, tags, written);
	saved = saved && make_state_save(&writer);
	if (!saved || !writer_end(&writer, keep.key))
	{
		platform_log("level keep: %s: %s: not kept", name, saved ? "no memory for it" : "this level cannot be kept");
		free(writer.bytes);
		return;
	}
	key_text(keep.key, key_word);
	if (disk_folder())
	{
		record_path(path, sizeof(path), game, keep.key_folder, name);
		if (disk_write(path, writer.bytes, writer.size))
			platform_log("level keep: %s: kept (key %s, %llu KB) in %.0f ms", name, key_word, writer.size >> 10,
				(vita_host_time_us() - started) / 1000.0);
		else
			platform_log("level keep: %s: %s could not be written (%s): not kept", name, path, strerror(errno));
		free(writer.bytes);
		return;
	}
	memory_keep(game, keep.key_folder, name, writer.bytes, writer.size);
	platform_log("level keep: %s: kept in memory (key %s, %llu KB; %llu KB in all)", name, key_word, writer.size >> 10,
		keep.memory_bytes >> 10);
}
/* (HALO_LEVEL_KEEP_AUDIT=<folder>, a test's: tools/level_keep_audit.py) the
program's own writable memory - its data and bss - after each level load,
to <folder>/<n>-<map>.bin: (its offset from the program's base, its size,
its bytes) for each range. A kept level and a made one, compared, show a
static the make writes that no H2_MAKE_STATE block covers */
void h2_level_keep_audit(char const *map_name)
{
#ifdef __linux__
	static int serial;
	char const *folder = getenv("HALO_LEVEL_KEEP_AUDIT");
	char path[700], line[512], exe[512];
	FILE *maps, *out;
	long n;
	unsigned long long base = 0, last_end = 0;
	int in_exe = 0;
	char *c;

	if (!folder || !folder[0] || !map_name)
		return;
	n = (long)readlink("/proc/self/exe", exe, sizeof(exe) - 1);
	if (n <= 0)
		return;
	exe[n] = 0;
	snprintf(path, sizeof(path), "%s/%02d-%s.bin", folder, serial++, map_name);
	for (c = path + strlen(folder) + 1; *c; c++)
		if (*c == '\\' || *c == '/' || *c == '@')
			*c = '_';
	maps = fopen("/proc/self/maps", "r");
	out = fopen(path, "wb");
	while (maps && out && fgets(line, sizeof(line), maps))
	{
		unsigned long long start, end, offset, relative, size;
		char perms[8], file[400];
		int fields;

		file[0] = 0;
		fields = sscanf(line, "%llx-%llx %7s %llx %*s %*s %399s", &start, &end, perms, &offset, file);
		if (fields < 4)
			continue;
		if (file[0] && !strcmp(file, exe))
		{
			if (!base)
				base = start - offset;
			in_exe = 1;
			last_end = end;
			if (perms[1] != 'w')
				continue;
		}
		else if (in_exe && !file[0] && start == last_end && perms[1] == 'w')
			in_exe = 0; /* (the bss after the data) */
		else
		{
			in_exe = 0;
			continue;
		}
		relative = start - base;
		size = end - start;
		fwrite(&relative, 8, 1, out);
		fwrite(&size, 8, 1, out);
		fwrite((void const *)(uintptr_t)start, 1, (size_t)size, out);
	}
	if (maps)
		fclose(maps);
	if (out)
		fclose(out);
	platform_log("level keep: %s: the program's memory written to %s", map_name, out ? path : "(nowhere: it could not be written)");
#elif defined(__APPLE__)
	/* (macOS: the program's own __DATA segments - its data, bss and common -, at their offsets from its __TEXT
	segment's address as linked: nm's addresses less __TEXT's) */
	static int serial;
	char const *folder = getenv("HALO_LEVEL_KEEP_AUDIT");
	struct mach_header_64 const *header = (struct mach_header_64 const *)_dyld_get_image_header(0);
	struct load_command const *command;
	unsigned long long slide = (unsigned long long)_dyld_get_image_vmaddr_slide(0), text = 0;
	char path[700];
	unsigned long k;
	FILE *out;
	char *c;

	if (!folder || !folder[0] || !map_name || !header || header->magic != MH_MAGIC_64)
		return;
	snprintf(path, sizeof(path), "%s/%02d-%s.bin", folder, serial++, map_name);
	for (c = path + strlen(folder) + 1; *c; c++)
		if (*c == '\\' || *c == '/' || *c == '@')
			*c = '_';
	out = fopen(path, "wb");
	command = (struct load_command const *)(header + 1);
	for (k = 0; k < header->ncmds; k++, command = (struct load_command const *)((char const *)command + command->cmdsize))
		if (command->cmd == LC_SEGMENT_64 && !strcmp(((struct segment_command_64 const *)command)->segname, "__TEXT"))
			text = ((struct segment_command_64 const *)command)->vmaddr;
	command = (struct load_command const *)(header + 1);
	for (k = 0; out && k < header->ncmds; k++, command = (struct load_command const *)((char const *)command + command->cmdsize))
	{
		struct segment_command_64 const *segment = (struct segment_command_64 const *)command;
		unsigned long long relative, size;

		if (command->cmd != LC_SEGMENT_64 || strncmp(segment->segname, "__DATA", 6) || !strcmp(segment->segname, "__DATA_CONST"))
			continue;
		relative = segment->vmaddr - text;
		size = segment->vmsize;
		fwrite(&relative, 8, 1, out);
		fwrite(&size, 8, 1, out);
		fwrite((void const *)(uintptr_t)(segment->vmaddr + slide), 1, (size_t)size, out);
	}
	if (out)
		fclose(out);
	platform_log("level keep: %s: the program's memory written to %s", map_name, out ? path : "(nowhere: it could not be written)");
#else
	(void)map_name;
#endif
}

#endif
