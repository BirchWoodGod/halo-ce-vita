/*
H2_MAP_STORAGE_TEST.C

The rules an MCC Halo 2 map's file is read by (h2_map_storage.h) and the
names of MCC Workshop levels and their base folders, Halo 2's and Halo 3's
(h2_workshop_maps.c), on headers and chunks
made here and zlib streams tools/test_h2_map_storage.py wrote: one whole,
one without its end, one damaged. No game assets.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../../third_party/zlib/zlib_prefixed.h"
#include "../game/halo2/h2_map_storage.h"
#include "../game/halo2/h2_workshop_maps.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* (h2_workshop_maps.c's: the game's log) */
void platform_log(const char *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	va_end(arguments);
	(void)format;
}

static int failures;

#define CHECK(condition) \
	do \
	{ \
		if (!(condition)) \
		{ \
			fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

static void put32(unsigned char *p, unsigned long value)
{
	p[0] = (unsigned char)value;
	p[1] = (unsigned char)(value >> 8);
	p[2] = (unsigned char)(value >> 16);
	p[3] = (unsigned char)(value >> 24);
}

/* a version 13 header: its whole size, chunk table and count */
static void header_make(unsigned char *h, unsigned long whole, unsigned long table, unsigned long count)
{
	memset(h, 0, H2_MAP_STORAGE_HEADER_SIZE);
	put32(h, H2_MAP_STORAGE_SIGNATURE);
	put32(h + 4, 13);
	put32(h + 8, whole);
	put32(h + 0x310, table);
	put32(h + 0x314, count);
}

static unsigned char *file_read(char const *folder, char const *name, unsigned long *size)
{
	char path[1024];
	unsigned char *bytes;
	FILE *file;
	long length;

	snprintf(path, sizeof(path), "%s/%s", folder, name);
	if (!(file = fopen(path, "rb")) || fseek(file, 0, SEEK_END) || (length = ftell(file)) < 0 || fseek(file, 0, SEEK_SET) ||
		!(bytes = malloc((size_t)length + 1)) || fread(bytes, 1, (size_t)length, file) != (size_t)length)
	{
		fprintf(stderr, "%s: not read\n", path);
		exit(2);
	}
	fclose(file);
	*size = (unsigned long)length;
	return bytes;
}

static void test_storage(void)
{
	unsigned char h[H2_MAP_STORAGE_HEADER_SIZE];
	unsigned long whole = H2_MAP_STORAGE_HEADER_SIZE + 3 * H2_MAP_STORAGE_CHUNK_SIZE + 100, size, offset;

	/* (whole: +8 is the file's size, whatever the table says - Halo 2
	Third Person's stale stock tables, sizes past the file's end) */
	header_make(h, whole, 0x380, 0);
	CHECK(h2_map_storage(h, sizeof(h), whole) == _h2_map_stored_whole);
	header_make(h, whole, 0x123456, 37);
	CHECK(h2_map_storage(h, sizeof(h), whole) == _h2_map_stored_whole);
	header_make(h, whole, 0x380, 4);
	CHECK(h2_map_storage(h, sizeof(h), whole) == _h2_map_stored_whole);
	/* (chunks: one each 0x40000 bytes, the table inside the file) */
	header_make(h, whole, 0x380, 4);
	CHECK(h2_map_storage(h, sizeof(h), 0x380 + 4 * 8 + 5000) == _h2_map_stored_chunks);
	/* (a +0x314 of 0 is not "uncompressed": not whole, no table, refused) */
	header_make(h, whole, 0x380, 0);
	CHECK(h2_map_storage(h, sizeof(h), whole - 1) == _h2_map_stored_none);
	/* (a stale table on a map that is not whole: refused) */
	header_make(h, whole, 0x380, 37);
	CHECK(h2_map_storage(h, sizeof(h), 600000) == _h2_map_stored_none);
	header_make(h, whole, 0x380, 3);
	CHECK(h2_map_storage(h, sizeof(h), 600000) == _h2_map_stored_none);
	/* (the table past the file's end, or before the header's) */
	header_make(h, whole, 600000 - 16, 4);
	CHECK(h2_map_storage(h, sizeof(h), 600000) == _h2_map_stored_none);
	header_make(h, whole, 0x100, 4);
	CHECK(h2_map_storage(h, sizeof(h), 600000) == _h2_map_stored_none);
	/* (not a version 13 map, too short, too large) */
	header_make(h, whole, 0x380, 4);
	put32(h + 4, 8);
	CHECK(h2_map_storage(h, sizeof(h), whole) == _h2_map_stored_none);
	header_make(h, whole, 0x380, 4);
	put32(h, 0x64616568UL);
	CHECK(h2_map_storage(h, sizeof(h), whole) == _h2_map_stored_none);
	header_make(h, whole, 0x380, 4);
	CHECK(h2_map_storage(h, 0x37F, whole) == _h2_map_stored_none);
	CHECK(h2_map_storage(NULL, 0, whole) == _h2_map_stored_none);
	header_make(h, 0x60000001UL, 0x380, 0);
	CHECK(h2_map_storage(h, sizeof(h), 0x60000001ULL) == _h2_map_stored_none);
	header_make(h, 0x100, 0x380, 0);
	CHECK(h2_map_storage(h, sizeof(h), 0x100) == _h2_map_stored_none);
	/* (the largest the survey saw stored whole, 1.19 GB, read) */
	header_make(h, 1277000000UL, 0, 0);
	CHECK(h2_map_storage(h, sizeof(h), 1277000000ULL) == _h2_map_stored_whole);

	/* (a whole map's chunks: stored, in place, the last the rest) */
	CHECK(h2_map_storage_whole_chunks(whole) == 4);
	CHECK(h2_map_storage_whole_chunks(H2_MAP_STORAGE_HEADER_SIZE) == 0);
	CHECK(h2_map_storage_whole_chunks(H2_MAP_STORAGE_HEADER_SIZE + H2_MAP_STORAGE_CHUNK_SIZE) == 1);
	h2_map_storage_whole_chunk(whole, 0, &size, &offset);
	CHECK((long)size == -(long)H2_MAP_STORAGE_CHUNK_SIZE && offset == H2_MAP_STORAGE_HEADER_SIZE);
	h2_map_storage_whole_chunk(whole, 3, &size, &offset);
	CHECK((long)size == -100 && offset == H2_MAP_STORAGE_HEADER_SIZE + 3 * H2_MAP_STORAGE_CHUNK_SIZE);
}

static void test_inflate(char const *folder)
{
	unsigned long plain_size, ended_size, open_size, damaged_size;
	unsigned char *plain = file_read(folder, "plain.bin", &plain_size);
	unsigned char *ended = file_read(folder, "ended.bin", &ended_size);
	unsigned char *open = file_read(folder, "open.bin", &open_size);
	unsigned char *damaged = file_read(folder, "damaged.bin", &damaged_size);
	unsigned char *out = malloc(plain_size + 64);

	CHECK(out != NULL);
	if (!out)
		return;
	/* (a stream with its end: the bytes, and no more however much room) */
	memset(out, 0xCD, plain_size + 64);
	CHECK(h2_map_storage_inflate(ended, ended_size, out, plain_size + 64) == (long)plain_size);
	CHECK(!memcmp(out, plain, plain_size));
	/* (without its end, as H2A Third Person's chunks: the bytes asked for) */
	memset(out, 0xCD, plain_size + 64);
	CHECK(h2_map_storage_inflate(open, open_size, out, plain_size) == (long)plain_size);
	CHECK(!memcmp(out, plain, plain_size));
	/* (and asked for more than it holds: what it holds, which the caller
	finds short - h2_cache.c keeps a chunk only when it is whole) */
	CHECK(h2_map_storage_inflate(open, open_size, out, plain_size + 64) == (long)plain_size);
	/* (less room: the room's bytes) */
	CHECK(h2_map_storage_inflate(ended, ended_size, out, 1000) == 1000);
	CHECK(!memcmp(out, plain, 1000));
	/* (damaged: -1, never bytes taken for good) */
	CHECK(h2_map_storage_inflate(damaged, damaged_size, out, plain_size) == -1);
	/* (cut short: fewer bytes than asked, noticed by the count) */
	CHECK(h2_map_storage_inflate(ended, ended_size / 2, out, plain_size) < (long)plain_size);
	CHECK(h2_map_storage_inflate(ended, 1, out, plain_size) == -1);
	free(out);
	free(plain);
	free(ended);
	free(open);
	free(damaged);
}

static void test_level_names(void)
{
	char id[H2_WORKSHOP_ID_SIZE], stem[H2_WORKSHOP_STEM_SIZE], level[64];

	/* (<file>@<item id>, or a path's last part) */
	CHECK(h2_workshop_level_parse("megacoag@3115799164", id, stem, sizeof(stem)));
	CHECK(!strcmp(id, "3115799164") && !strcmp(stem, "megacoag"));
	CHECK(h2_workshop_level_parse("scenarios\\solo\\04a_gasgiant@3809858693\\04a_gasgiant@3809858693", id, stem,
		sizeof(stem)));
	CHECK(!strcmp(id, "3809858693") && !strcmp(stem, "04a_gasgiant"));
	/* (not one: a stock name, a pack's, no id, no file) */
	CHECK(!h2_workshop_level_parse("lockout", id, stem, sizeof(stem)));
	CHECK(!h2_workshop_level_parse("lockout@halo2", id, stem, sizeof(stem)));
	CHECK(!h2_workshop_level_parse("lockout@", id, stem, sizeof(stem)));
	CHECK(!h2_workshop_level_parse("@3115799164", id, stem, sizeof(stem)));
	CHECK(!h2_workshop_level_parse("lockout@31157x9164", id, stem, sizeof(stem)));
	CHECK(!h2_workshop_level_parse("lockout@123456789012345678901234", id, stem, sizeof(stem)));
	CHECK(!h2_workshop_level_parse(NULL, id, stem, sizeof(stem)));
	CHECK(!h2_workshop_level_parse("", id, stem, sizeof(stem)));
	/* (a level's name fits a cache header's 31 letters: a long file's cut) */
	CHECK(h2_workshop_level_name("3115799164", "megacoag", level, sizeof(level)) && !strcmp(level, "megacoag@3115799164"));
	CHECK(h2_workshop_level_name("3115799164", "an_extremely_long_map_file_name_indeed", level, sizeof(level)));
	CHECK(strlen(level) == H2_WORKSHOP_LEVEL_LETTERS);
	CHECK(!strncmp(level, "an_extremely_long_ma", 20) && !strcmp(level + 20, "@3115799164"));
	CHECK(h2_workshop_level_parse(level, id, stem, sizeof(stem)) && !strcmp(stem, "an_extremely_long_ma"));
	CHECK(!h2_workshop_level_name("31157x9164", "megacoag", level, sizeof(level)));
	CHECK(!h2_workshop_level_name("3115799164", "", level, sizeof(level)));
	CHECK(!h2_workshop_level_name("123456789012345678901234567890", "a", level, sizeof(level)));
	CHECK(!h2_workshop_level_name("3115799164", "megacoag", level, 8));

	/* (the level's folder: the item's, kept) */
	CHECK(h2_workshop_level_folder("megacoag@3115799164") &&
		!strcmp(h2_workshop_level_folder("megacoag@3115799164"), "d:\\maps_halo2_workshop\\3115799164\\"));
	CHECK(h2_workshop_level_folder("chronopolis@3115799164") == h2_workshop_level_folder("megacoag@3115799164"));
	CHECK(!h2_workshop_level_folder("lockout"));
	CHECK(h2_map_storage_workshop_folder(h2_workshop_level_folder("megacoag@3115799164")));
	CHECK(h2_map_storage_workshop_folder("D:/MAPS_HALO2_WORKSHOP/3115799164/maps/"));
	CHECK(!h2_map_storage_workshop_folder("d:\\maps_halo2\\"));
	CHECK(!h2_map_storage_workshop_folder("d:\\maps_halo2_workshop\\"));
	CHECK(!h2_map_storage_workshop_folder("d:\\maps_halo2_workshop\\x\\"));
	CHECK(!h2_map_storage_workshop_folder(NULL));
	/* (a folder that isn't an item's: its shared files the stock folder's) */
	CHECK(!strcmp(h2_workshop_base_folder("d:\\maps_halo2\\", "shared.map", "d:\\stock\\"), "d:\\stock\\"));
	CHECK(!h2_workshop_has_own_shared("d:\\maps_halo2\\"));
}

/* (the items' base files, as the test's folder holds them: files named by
the game's paths, which a POSIX file name may be - the game's fopen
translates them, this test's opens them as they are) */
static void test_base_folders(void)
{
	char const *stock = "d:\\maps_halo2\\";

	/* (none: MCC's for every file) */
	CHECK(!strcmp(h2_workshop_base_folder("d:\\maps_halo2_workshop\\100\\", "shared.map", stock), stock));
	CHECK(!h2_workshop_has_own_shared("d:\\maps_halo2_workshop\\100\\"));
	/* (MCC's layout first, over maps\\; a file it lacks MCC's) */
	CHECK(!strcmp(h2_workshop_base_folder("d:\\maps_halo2_workshop\\200\\", "shared.map", stock),
		"d:\\maps_halo2_workshop\\200\\halo2\\h2_maps_win64_dx11\\"));
	CHECK(!strcmp(h2_workshop_base_folder("d:\\maps_halo2_workshop\\200\\", "textures.dat", stock),
		"d:\\maps_halo2_workshop\\200\\halo2\\h2_maps_win64_dx11\\"));
	CHECK(!strcmp(h2_workshop_base_folder("d:\\maps_halo2_workshop\\200\\", "sounds_neutral.dat", stock), stock));
	CHECK(h2_workshop_has_own_shared("d:\\maps_halo2_workshop\\200\\"));
	/* (then h2_maps_win64_dx11\\, then maps\\) */
	CHECK(!strcmp(h2_workshop_base_folder("d:\\maps_halo2_workshop\\300\\", "shared.map", stock),
		"d:\\maps_halo2_workshop\\300\\h2_maps_win64_dx11\\"));
	CHECK(!strcmp(h2_workshop_base_folder("d:\\maps_halo2_workshop\\400\\maps\\", "SHARED.MAP", stock),
		"d:\\maps_halo2_workshop\\400\\maps\\"));
	/* (textures.dat alone: the item's textures, MCC's shared.map) */
	CHECK(!strcmp(h2_workshop_base_folder("d:\\maps_halo2_workshop\\500\\", "textures.dat", stock),
		"d:\\maps_halo2_workshop\\500\\maps\\"));
	CHECK(!strcmp(h2_workshop_base_folder("d:\\maps_halo2_workshop\\500\\", "shared.map", stock), stock));
	CHECK(!h2_workshop_has_own_shared("d:\\maps_halo2_workshop\\500\\"));
}

/* Halo 3's: an item that ships shared.map keeps it in halo3\maps\ (23 of
the 24 surveyed) or maps\; its campaign.map with it when it ships one (20
items: a 16 KB stub), MCC's when it doesn't; textures.dat alone is no base */
static void test_h3_base_folders(void)
{
	char const *stock = "d:\\maps_halo3\\";

	CHECK(h3_workshop_level_folder("koi_swamp@3853849156") &&
		!strcmp(h3_workshop_level_folder("koi_swamp@3853849156"), "d:\\maps_halo3_workshop\\3853849156\\"));
	CHECK(h3_workshop_level_folder("sandbox@3853849156") == h3_workshop_level_folder("koi_swamp@3853849156"));
	CHECK(!h3_workshop_level_folder("guardian@halo3"));
	CHECK(h3_map_storage_workshop_folder(h3_workshop_level_folder("koi_swamp@3853849156")));
	CHECK(!h2_map_storage_workshop_folder(h3_workshop_level_folder("koi_swamp@3853849156")));
	CHECK(!h3_map_storage_workshop_folder(h2_workshop_level_folder("megacoag@3115799164")));
	CHECK(!h3_map_storage_workshop_folder("d:\\maps_halo3\\"));
	/* (a map outside an item: its own folder, as before) */
	CHECK(!strcmp(h3_workshop_shared_folder("d:\\maps_halo3\\", "shared.map"), "d:\\maps_halo3\\"));
	CHECK(!strcmp(h3_workshop_shared_folder("d:\\somewhere\\", "campaign.map"), "d:\\somewhere\\"));
	/* (A and B: no base, MCC's) */
	CHECK(!strcmp(h3_workshop_shared_folder("d:\\maps_halo3_workshop\\100\\", "shared.map"), stock));
	CHECK(!h3_workshop_has_own_shared("d:\\maps_halo3_workshop\\100\\"));
	/* (C: halo3\maps\ with both files, over maps\) */
	CHECK(!strcmp(h3_workshop_shared_folder("d:\\maps_halo3_workshop\\600\\", "shared.map"),
		"d:\\maps_halo3_workshop\\600\\halo3\\maps\\"));
	CHECK(!strcmp(h3_workshop_shared_folder("d:\\maps_halo3_workshop\\600\\", "CAMPAIGN.MAP"),
		"d:\\maps_halo3_workshop\\600\\halo3\\maps\\"));
	CHECK(h3_workshop_has_own_shared("d:\\maps_halo3_workshop\\600\\"));
	/* (shared.map alone in maps\: campaign.map MCC's) */
	CHECK(!strcmp(h3_workshop_shared_folder("d:\\maps_halo3_workshop\\700\\", "shared.map"),
		"d:\\maps_halo3_workshop\\700\\maps\\"));
	CHECK(!strcmp(h3_workshop_shared_folder("d:\\maps_halo3_workshop\\700\\", "campaign.map"), stock));
	/* (textures.dat alone is Halo 2's rule, not Halo 3's) */
	CHECK(!strcmp(h3_workshop_shared_folder("d:\\maps_halo3_workshop\\800\\", "shared.map"), stock));
	CHECK(!h3_workshop_has_own_shared("d:\\maps_halo3_workshop\\800\\"));
	/* (the same id under Halo 2's folder is another item's look-up) */
	CHECK(!strcmp(h2_workshop_base_folder("d:\\maps_halo2_workshop\\600\\", "shared.map", "d:\\maps_halo2\\"),
		"d:\\maps_halo2\\"));
}

int main(int argc, char **argv)
{
	if (argc != 2)
	{
		fprintf(stderr, "usage: %s <folder of the streams>\n", argv[0]);
		return 2;
	}
	test_storage();
	test_inflate(argv[1]);
	test_level_names();
	if (chdir(argv[1]))
		return 2;
	test_base_folders();
	test_h3_base_folders();
	if (failures)
		fprintf(stderr, "%d failed\n", failures);
	return failures ? 1 : 0;
}
