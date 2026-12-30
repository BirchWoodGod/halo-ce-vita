"""Halo 2's tags read where they lie (port/linux/game/halo2/h2_tags.c, on
port/common/native/game/native_tags.c and native_pages.c;
docs/halo2-native.md).

h2_tags.c, native_tags.c, native_pages.c and the level make's reader
(h2_cache.c) are compiled as they are, as the 64-bit builds compile them
(tools/lp64_rewrite.py), with the port's zlib and small stand-ins for the
game's headers, into a harness that opens each map both ways.

Without maps: a made-up MCC file (a stored chunk and a deflated one) is read
through its pages.

With HALO_H2_XBOX_MAPS (the Xbox's Halo 2 maps, version 8) and/or
HALO_H2_MCC_MAPS (MCC's, version 13, with shared.map), each of the twelve
maps the Xbox shipped with is opened and:
- the tag table agrees with the make's reader tag by tag (group, datum,
  name, size), a wrong salt names none, and each tag's bytes in place are
  the bytes the make's reader gives (its translation and title-update
  values off: the files as they are);
- the netgame items and flags read through the pointer views give the
  make's lines (h2_level.c's netgame item and netgame flags lines, from the
  make's reader);
- with both folders, the two sets agree where MapDiff measured them alike:
  the starting locations, netgame flags and netgame items, element by
  element (references by their tags' names). Beaver Creek's two teleporter
  exits are the title update's on MCC's: the update's words are written
  over the Xbox's (h2_tags_word_set) and then they agree too. Each physics
  model's rigid bodies and shapes, read on MCC's through its layout
  (h2_tag_layout_*), agree with the Xbox's.
Nothing is written to the files; the maps are read in place. Skipped
without the folders: no map is fetched from anywhere."""
import math
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HALO2 = ROOT / "port/linux/game/halo2"
NATIVE = ROOT / "port/common/native/game"
ZLIB = ROOT / "port/third_party/zlib"
# (Halo 2 mode's folder's files the units include)
REWRITTEN = {"h2_tags.c", "h2_tags.h", "h2_xbox_tags.inc", "h2_cache.c", "h2_cache.h", "h2_map_storage.h", "h2_tag_dump.h", "h2_heap.h",
             "h2_build_heap.h"}
UNITS = [HALO2 / "h2_tags.c", HALO2 / "h2_cache.c", NATIVE / "native_tags.c", NATIVE / "native_pages.c"]
MAPS = ["ascension", "beavercreek", "burial_mounds", "coagulation", "colossus", "cyclotron", "foundation", "headlong",
        "lockout", "midship", "waterworks", "zanzibar"]

CSERIES = r"""
#ifndef STAND_IN_CSERIES
#define STAND_IN_CSERIES
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
#endif
"""

HARNESS = r"""
#include "cseries.h"
#include "h2_cache.h"
#include "h2_tags.h"
#include "native_pages.h"
#include "../../../third_party/zlib/zlib_prefixed.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <sys/resource.h>

/* ---------- stand-ins for what the make's reader calls of the game */

void platform_log(char const *format, ...)
{
	(void)format;
}
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size)
{
	snprintf(host_path, host_path_size, "%s", xbox_path);
}
unsigned long long vita_host_time_us(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned long long)t.tv_sec * 1000000ULL + (unsigned long long)t.tv_nsec / 1000ULL;
}
int halo_thread_index(void) { return 0; }
int halo_game_thread_index(void) { return 0; }
unsigned long system_milliseconds(void) { return (unsigned long)(vita_host_time_us() / 1000); }
void platform_heap_usage(unsigned long *in_use, unsigned long *capacity) { *in_use = 0; *capacity = 0x7FFFFFFF; }
char const *h2_resource_directory(char const *preferred, char const *file) { (void)file; return preferred; }
/* (the files as they are: no translation, no title update's values) */
void h2_xbox_tags_translate(struct h2_cache *cache) { (void)cache; }
void h2_xbox_values_apply(struct h2_cache *cache) { (void)cache; }
void h2_xbox_flags_apply(struct h2_cache *cache) { (void)cache; }
void h2_build_heap_pressure_add(void (*release)(void)) { (void)release; }
void h2_build_heap_pressure_remove(void (*release)(void)) { (void)release; }
void *h2_user_block_alloc(unsigned long size) { (void)size; return NULL; }
int h2_user_block_free(void *data) { (void)data; return 0; }
void h2_tag_dump_cache(struct h2_cache *cache) { (void)cache; }

static double now_ms(void)
{
	return vita_host_time_us() / 1000.0;
}

static int failures;
#define CHECK(what, ok) do { if (!(ok)) { failures++; if (failures < 30) printf("FAIL %s (tag %ld)\n", what, (long)i); } } while (0)

static char const *fourcc(unsigned long g, char *out)
{
	out[0] = (char)(g >> 24); out[1] = (char)(g >> 16); out[2] = (char)(g >> 8); out[3] = (char)g; out[4] = 0;
	return out;
}

/* the table against the make's reader, tag by tag */
static void table_check(struct h2_cache *cache, struct h2_tags *tags)
{
	struct native_tags *table = h2_tags_table(tags);
	long i = 0, with_data = 0, bytes_equal = 0, structures = 0;
	unsigned long long bytes = 0;

	CHECK("its count", table->count == h2_cache_tag_count(cache));
	CHECK("its scenario", h2_tags_scenario(tags) == h2_cache_scenario_tag(cache));
	for (i = 0; i < table->count && i < h2_cache_tag_count(cache); i++)
	{
		struct h2_cache_tag tag;
		boolean has = h2_cache_tag_get(cache, i, &tag) && tag.group_tag != 0xFFFFFFFFUL;
		void const *view = h2_tag_get(tags, i);

		CHECK("its name", !strcmp(native_tag_name(table, i), h2_cache_tag_name(cache, i)));
		if (!has)
		{
			CHECK("no tag", native_tag_group(table, i) == 0 && !view);
			continue;
		}
		CHECK("its group", native_tag_group(table, i) == tag.group_tag);
		CHECK("its datum", native_tag_datum(table, i) == tag.handle);
		CHECK("its index", native_tag_index(table, tag.handle) == i);
		CHECK("a wrong salt", native_tag_index(table, tag.handle ^ 0x10000UL) == NONE);
		CHECK("the old reader's index", h2_cache_tag_from_handle(cache, tag.handle) == i);
		if (!tag.address)
		{
			/* (the Xbox's structure BSP and lightmap: none until loaded) */
			if (tag.group_tag == 'sbsp' || tag.group_tag == 'ltmp')
				structures++;
			else
				CHECK("no data", !view);
			continue;
		}
		CHECK("its data", view != NULL);
		if (!view)
			continue;
		with_data++;
		CHECK("its size", h2_tag_size(tags, i) == tag.size);
		CHECK("try get", h2_tag_try_get(tags, tag.group_tag, tag.handle) == view);
		CHECK("try get by another group", !h2_tag_try_get(tags, 'zzzz', tag.handle));
		{
			void const *old = h2_cache_at(cache, tag.address, tag.size);

			CHECK("the old reader has it", old != NULL);
			if (old && !memcmp(old, view, tag.size))
				bytes_equal++;
			else
				CHECK("its bytes", 0);
			bytes += tag.size;
		}
		if (tag.group_tag == 'weap')
		{
			CHECK("a weapon is an item", native_tag_is_group(table, i, 'item'));
			CHECK("a weapon is an object", native_tag_is_group(table, i, 'obje'));
			CHECK("a weapon is no vehicle", !native_tag_is_group(table, i, 'vehi'));
		}
	}
	printf("tags %ld with_data %ld equal %ld bytes %llu structures_unloaded %ld\n", (long)table->count, with_data, bytes_equal,
		bytes, structures);
	/* the loaded structure BSP, both ways */
	{
		unsigned long structure_bsp = 0, lightmap = 0;
		char why[160];
		long t = h2_cache_structure_tag(cache, 0);
		void const *view;

		i = t;
		CHECK("a structure BSP", h2_tags_structure_count(tags) == h2_cache_structure_count(cache) && h2_tags_structure_count(tags) > 0);
		CHECK("it loads", h2_cache_structure_load(cache, 0, &structure_bsp, &lightmap, why, sizeof(why)));
		CHECK("it selects", h2_tags_structure_select(tags, 0));
		view = h2_tag_get(tags, t);
		CHECK("its tag in place", view != NULL && view == h2_tag_pointer(tags, structure_bsp, 0x23C));
		CHECK("its bytes", view && !memcmp(view, h2_cache_at(cache, structure_bsp, 0x23C), 0x23C));
		/* (its collision BSP's eight blocks - nodes, planes, leaves, 2D
		references and nodes, surfaces, edges, vertices -, as the make reads
		them: sbsp 0x14, 0x40 each) */
		{
			static unsigned long const sizes[8] = { 8, 16, 4, 4, 16, 8, 12, 16 };
			long count = 0, old_count = 0, k, total = 0;
			unsigned long old_elements = 0;
			unsigned char const *collision = h2_tag_block(tags, view ? (unsigned char const *)view + 0x14 : NULL, 0x40, &count);

			h2_cache_block(cache, structure_bsp + 0x14, 0x40, &old_count, &old_elements);
			CHECK("its collision BSP", count == old_count && count > 0);
			for (k = 0; count > 0 && k < 8; k++)
			{
				long n = 0, old_n = 0;
				unsigned long old_at = 0;
				void const *a = h2_tag_block(tags, collision + 8 * k, sizes[k], &n);

				h2_cache_block(cache, old_elements + 8 * k, sizes[k], &old_n, &old_at);
				CHECK("its collision block", n == old_n && (!n || !memcmp(a, h2_cache_at(cache, old_at, n * sizes[k]), n * sizes[k])));
				total += n;
			}
			printf("structure %ld collision %ld elements %ld\n", t, count, total);
		}
	}
	/* string ids: the scenario's netgame flags have none; the globals' first
	strings read alike on the MCC side (the Xbox's old reader gives none) */
	{
		char text[256];
		long k, alike = 0, said = 0;

		for (k = 1; k < 64; k++)
		{
			unsigned long id = (unsigned long)k;
			char const *native = h2_tags_string(tags, id);

			if (native[0])
				said++;
			if (h2_cache_string(cache, id, text, sizeof(text)))
				alike += !strcmp(text, native);
			else if (h2_cache_is_mcc(cache))
				alike += !native[0];
		}
		printf("strings said %ld alike %ld\n", said, alike);
	}
}

/* the netgame items and flags as the make's lines (h2_level.c), from both readers */
static void netgame_lines(struct h2_cache *cache, struct h2_tags *tags, int print)
{
	static char const *const names[19] =
	{
		"ctf flag", "ctf return", "bomb", "bomb return", "oddball", "unused", "race", "teleporter",
		"teleporter exit", "headhunter", "territory", "hill 0", "hill 1", "hill 2", "hill 3", "hill 4",
		"hill 5", "hill 6", "hill 7",
	};
	struct h2_cache_tag scenario;
	void const *root = h2_tag_get(tags, h2_tags_scenario(tags));
	long count = 0, old_count = 0, i = 0, t;
	unsigned long old_items = 0;
	unsigned char const *items;
	long counts[19] = { 0 }, old_counts[19] = { 0 };
	char line[512], old_line[512], text[512];
	int length = 0;

	h2_cache_tag_get(cache, h2_cache_scenario_tag(cache), &scenario);
	items = h2_tag_block(tags, (unsigned char const *)root + 0x120, 0x90, &count);
	h2_cache_block(cache, scenario.address + 0x120, 0x90, &old_count, &old_items);
	CHECK("its netgame items", count == old_count && count > 0);
	for (i = 0; i < count && i < old_count; i++)
	{
		unsigned char const *h = items + 0x90 * i, *o = h2_cache_at(cache, old_items + 0x90 * i, 0x90);
		long collection = h2_tag_reference(tags, h + 0x58), old_collection = h2_cache_reference(cache, old_items + 0x90 * i + 0x58);

		snprintf(line, sizeof(line), "netgame item %ld: %s (game types %d %d %d %d, classification %d, at %.2f %.2f %.2f)", i,
			collection != NONE ? native_tag_name(h2_tags_table(tags), collection) : "(none)",
			h2_tag_s16(h, 4), h2_tag_s16(h, 6), h2_tag_s16(h, 8), h2_tag_s16(h, 10), (signed char)h[0x14],
			h2_tag_real(h, 0x40), h2_tag_real(h, 0x44), h2_tag_real(h, 0x48));
		snprintf(old_line, sizeof(old_line), "netgame item %ld: %s (game types %d %d %d %d, classification %d, at %.2f %.2f %.2f)", i,
			old_collection != NONE ? h2_cache_tag_name(cache, old_collection) : "(none)",
			h2_tag_s16(o, 4), h2_tag_s16(o, 6), h2_tag_s16(o, 8), h2_tag_s16(o, 10), (signed char)o[0x14],
			h2_tag_real(o, 0x40), h2_tag_real(o, 0x44), h2_tag_real(o, 0x48));
		CHECK("the make's netgame item line", !strcmp(line, old_line));
		if (print)
			printf("%s\n", line);
	}
	{
		unsigned long old_flags = 0;
		unsigned char const *flags = h2_tag_block(tags, (unsigned char const *)root + 0x118, 0x20, &count);

		h2_cache_block(cache, scenario.address + 0x118, 0x20, &old_count, &old_flags);
		CHECK("its netgame flags", count == old_count && count > 0);
		for (i = 0; i < count && i < old_count; i++)
		{
			short type = h2_tag_s16(flags + 0x20 * i, 0x10);
			unsigned char const *o = h2_cache_at(cache, old_flags + 0x20 * i, 0x20);
			short old_type = o ? h2_tag_s16(o, 0x10) : NONE;

			if (type >= 0 && type < 19)
				counts[type]++;
			if (old_type >= 0 && old_type < 19)
				old_counts[old_type]++;
		}
		text[0] = 0;
		for (t = 0; t < 19; t++)
		{
			if (counts[t])
				length += snprintf(text + length, sizeof(text) - length, "%s%s %ld", length ? ", " : "", names[t], counts[t]);
		}
		i = 0;
		CHECK("the make's netgame flags line", !memcmp(counts, old_counts, sizeof(counts)));
		if (print)
			printf("netgame flags: %s\n", text);
	}
}

static unsigned long key_of(struct h2_tags *tags, long index)
{
	return index == NONE ? 0 : native_tag_key(native_tag_group(h2_tags_table(tags), index), native_tag_name(h2_tags_table(tags), index));
}

/* a block's elements as text: each element's bytes in hex, its references
(at refs) as their tags' keys */
static void block_print(struct h2_tags *tags, char const *label, void const *root, unsigned long field, unsigned long size,
	unsigned long const *refs, int ref_count)
{
	long count = 0, i;
	unsigned char const *elements = h2_tag_block(tags, (unsigned char const *)root + field, size, &count);

	printf("block %s %ld\n", label, count);
	for (i = 0; i < count; i++)
	{
		unsigned char e[0x100];
		unsigned long k;
		int r;

		memcpy(e, elements + size * i, size);
		for (r = 0; r < ref_count; r++)
		{
			unsigned long key = key_of(tags, h2_tag_reference(tags, e + refs[r]));

			memset(e + refs[r], 0, 8);
			memcpy(e + refs[r] + 4, &key, 4);
		}
		printf("element %s %ld ", label, i);
		for (k = 0; k < size; k++)
			printf("%02x", e[k]);
		printf("\n");
	}
}

/* the title update's words on the Xbox's Beaver Creek (h2_xbox_tags.c's
table: its two teleporter exits, netgame flags 5 and 6, x) */
static void update_words(struct h2_tags *tags)
{
	static struct { long flag; float disc, update; } const words[] = { { 5, 18.3941002f, 19.1441002f }, { 6, -16.4426994f, -17.1926994f } };
	void const *root = h2_tag_get(tags, h2_tags_scenario(tags));
	int k;

	if (h2_tags_set(tags) != _h2_tags_set_xbox || strcmp(h2_tags_name(tags), "beavercreek"))
		return;
	for (k = 0; k < 2; k++)
	{
		unsigned char const *flag = h2_tag_block_element(tags, (unsigned char const *)root + 0x118, words[k].flag, 0x20);
		unsigned int bits;
		long i = k;

		/* (within h2_xbox_tags.c's own tolerance, h2x_same) */
		CHECK("the disc's word", flag && fabsf(h2_tag_real(flag, 0) - words[k].disc) <= 0.0001f * fabsf(words[k].disc));
		if (flag)
			printf("update word %ld: %.7f -> %.7f\n", words[k].flag, h2_tag_real(flag, 0), words[k].update);
		memcpy(&bits, &words[k].update, 4);
		CHECK("the update's word written", flag && h2_tags_word_set(tags, flag, bits));
		CHECK("the update's word read", flag && h2_tag_real(flag, 0) == words[k].update);
	}
	printf("update words 2\n");
}

/* each physics model's rigid bodies and shapes at the Xbox's offsets (MCC's
through its layout) */
static void physics_print(struct h2_tags *tags)
{
	static struct { unsigned long block, size; char const *label; unsigned long fields[4]; } const blocks[] =
	{
		{ 0x38, 0x90, "rigid", { 0x3C, 0x40, 0x44, 0x48 } },    /* mass, centre of mass */
		{ 0x48, 0x80, "sphere", { 0x2C, 0x70, 0x74, 0x78 } },   /* radius, translation */
		{ 0x60, 0x90, "box", { 0x30, 0x34, 0x38, 0x80 } },      /* half extents, translation */
	};
	struct native_tags *table = h2_tags_table(tags);
	long next = 0, index, models = 0;

	while ((index = native_tag_next(table, 'phmo', &next)) != NONE)
	{
		void const *root = h2_tag_get(tags, index);
		struct h2_tag_layout const *layout = h2_tag_layout_root(tags, 'phmo');
		int b;

		if (!root)
			continue;
		models++;
		printf("phmo %s", native_tag_name(table, index));
		for (b = 0; b < 3; b++)
		{
			struct h2_tag_layout const *element = h2_tag_layout_block(layout, blocks[b].block);
			unsigned long size = h2_tag_layout_size(element, blocks[b].size);
			long count = 0, e;
			unsigned char const *elements = h2_tag_block(tags, h2_tag_layout_field(layout, root, blocks[b].block, 8), size, &count);

			printf(" %s %ld", blocks[b].label, count);
			for (e = 0; e < count && e < 8; e++)
			{
				int f;

				for (f = 0; f < 4; f++)
				{
					void const *p = h2_tag_layout_field(element, elements + size * e, blocks[b].fields[f], 4);

					printf(" %.4f", p ? h2_tag_real(p, 0) : -999.0);
				}
			}
		}
		printf("\n");
	}
	printf("physics models %ld\n", models);
}

static void map_dump(char const *dir, char const *name)
{
	static unsigned long const item_refs[] = { 0x58 };
	char why[256] = "";
	double t0 = now_ms(), native_ms, old_ms;
	struct h2_tags *tags = h2_tags_open(dir, name, why, sizeof(why));
	struct h2_cache *cache;
	struct h2_tags_stats stats;
	void const *root;
	long i = 0;

	native_ms = now_ms() - t0;
	if (!tags)
	{
		printf("FAIL native open %s: %s\n", name, why);
		failures++;
		return;
	}
	t0 = now_ms();
	cache = h2_cache_open(dir, name, why, sizeof(why));
	old_ms = now_ms() - t0;
	CHECK("the old reader opens", cache != NULL);
	h2_tags_stats(tags, &stats);
	printf("open native %.2f ms old %.2f ms set %d scenario %s\n", native_ms, old_ms, (int)h2_tags_set(tags), h2_tags_scenario_path(tags));
	printf("open stats mapped %llu image %llu inflated %llu pages %ld table %llu\n", stats.mapped_bytes, stats.image_bytes,
		stats.inflated_bytes, stats.pages_inflated, stats.table_bytes);
	if (cache)
	{
		table_check(cache, tags);
		netgame_lines(cache, tags, 1);
	}
	update_words(tags);
	root = h2_tag_get(tags, h2_tags_scenario(tags));
	block_print(tags, "starting_locations", root, 0x100, 0x34, NULL, 0);
	block_print(tags, "netgame_flags", root, 0x118, 0x20, NULL, 0);
	block_print(tags, "netgame_items", root, 0x120, 0x90, item_refs, 1);
	physics_print(tags);
	h2_tags_stats(tags, &stats);
	printf("after stats inflated %llu pages %ld\n", stats.inflated_bytes, stats.pages_inflated);
	if (cache)
		h2_cache_close(cache);
	h2_tags_close(tags);
}

/* one open's time and peak memory (its own process: ru_maxrss) */
static void measure(char const *dir, char const *name, char const *which)
{
	char why[256] = "";
	struct rusage before, after;
	double t0;
	long long kb;
	unsigned long sum = 0;

	getrusage(RUSAGE_SELF, &before);
	t0 = now_ms();
	if (!strcmp(which, "native"))
	{
		struct h2_tags *tags = h2_tags_open(dir, name, why, sizeof(why));
		struct native_tags *table = tags ? h2_tags_table(tags) : NULL;
		long k, touched = 0;

		/* (and every tag's root read, as a level's load would) */
		for (k = 0; table && k < table->count; k++)
		{
			unsigned char const *root = h2_tag_get(tags, k);
			unsigned long at;

			touched += root != NULL;
			for (at = 0; root && at < h2_tag_size(tags, k); at += 64)
				sum += root[at];
		}
		printf("measure native %s %.2f ms roots %ld", name, now_ms() - t0, touched);
		if (tags)
			h2_tags_close(tags);
	}
	else
	{
		struct h2_cache *cache = h2_cache_open(dir, name, why, sizeof(why));
		long k, touched = 0;

		for (k = 0; cache && k < h2_cache_tag_count(cache); k++)
		{
			struct h2_cache_tag tag;

			unsigned char const *root = h2_cache_tag_get(cache, k, &tag) && tag.address ? h2_cache_at(cache, tag.address, tag.size) : NULL;
			unsigned long at;

			touched += root != NULL;
			for (at = 0; root && at < tag.size; at += 64)
				sum += root[at];
		}
		printf("measure old %s %.2f ms roots %ld", name, now_ms() - t0, touched);
		if (cache)
			h2_cache_close(cache);
	}
	getrusage(RUSAGE_SELF, &after);
	kb = (long long)after.ru_maxrss - (long long)before.ru_maxrss;
#ifdef __APPLE__
	kb /= 1024;
#endif
	printf(" peak_kb %lld sum %lu\n", kb, sum);
}

/* a made-up file of three pages - a header stored, a stored chunk, a
deflated one - read through its pages */
static void pages_check(char const *path)
{
	unsigned char plain[3 * 4096], packed[8192];
	FILE *f = fopen(path, "wb");
	struct native_file_map map;
	struct native_pages pages;
	unsigned long packed_size;
	long i = 0, k;

	for (k = 0; k < (long)sizeof(plain); k++)
		plain[k] = (unsigned char)(k * 7 + (k >> 8));
	/* (a raw deflate stream of one stored block: final, type 0, its length
	and the length's complement, the bytes) */
	packed[0] = 0x01;
	packed[1] = 0x00; packed[2] = 0x10;
	packed[3] = 0xFF; packed[4] = 0xEF;
	memcpy(packed + 5, plain + 8192, 4096);
	packed_size = 5 + 4096;
	fwrite(plain, 1, 8192, f);
	fwrite(packed, 1, packed_size, f);
	fclose(f);
	CHECK("the map", native_file_map_open(&map, path, 0, 8192 + packed_size, TRUE));
	CHECK("the pages", native_pages_begin(&pages, &map, NULL, sizeof(plain), 3));
	CHECK("page 0", native_pages_set(&pages, 0, NATIVE_PAGE_STORED, 0, 4096, 0, 4096));
	CHECK("page 1", native_pages_set(&pages, 1, NATIVE_PAGE_STORED, 4096, 4096, 4096, 4096));
	CHECK("page 2", native_pages_set(&pages, 2, NATIVE_PAGE_DEFLATE, 8192, packed_size, 8192, 4096));
	CHECK("a page over another", !native_pages_set(&pages, 2, NATIVE_PAGE_STORED, 0, 4096, 4000, 4096));
	CHECK("nothing yet", pages.pages_inflated == 0);
	CHECK("the last bytes", native_pages_read(&pages, 12000, 288) && !memcmp(native_pages_read(&pages, 12000, 288), plain + 12000, 288));
	CHECK("one page", pages.pages_inflated == 1);
	CHECK("across all three", native_pages_read(&pages, 100, 12000) && !memcmp(native_pages_read(&pages, 100, 12000), plain + 100, 12000));
	CHECK("all three", pages.pages_inflated == 3);
	CHECK("past the end", !native_pages_read(&pages, 12000, 289));
	native_pages_end(&pages);
	native_file_map_close(&map);
	printf("pages ok\n");
}

int main(int argc, char **argv)
{
	if (argc == 3 && !strcmp(argv[1], "pages"))
		pages_check(argv[2]);
	if (argc == 4 && !strcmp(argv[1], "map"))
		map_dump(argv[2], argv[3]);
	if (argc == 5 && !strcmp(argv[1], "measure"))
		measure(argv[2], argv[3], argv[4]);
	printf("failures %d\n", failures);
	return failures ? 1 : 0;
}
"""


@pytest.fixture(scope="module")
def binary(tmp_path_factory):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    directory = tmp_path_factory.mktemp("h2_native_tags")
    # (the units as the 64-bit builds compile them: rewritten so that `long`
    # keeps its 32 bits, tools/lp64_rewrite.py, in their own folders' places)
    copy = directory / "lp64"
    for folder_path in (HALO2, NATIVE):
        for path in sorted(folder_path.iterdir()):
            if path.suffix in (".c", ".h", ".inc") and (path.name in REWRITTEN or folder_path != HALO2):
                out = copy / path.relative_to(ROOT)
                out.parent.mkdir(parents=True, exist_ok=True)
                subprocess.run([sys.executable, str(ROOT / "tools/lp64_rewrite.py"), "--output", str(out), str(path)], check=True)
    # (their includes of ../../../third_party: the port's own, as it is)
    (copy / "port/third_party").symlink_to(ROOT / "port/third_party", target_is_directory=True)
    (directory / "cseries.h").write_text(CSERIES)
    harness = copy / HALO2.relative_to(ROOT) / "harness.c"
    subprocess.run([sys.executable, str(ROOT / "tools/lp64_rewrite.py"), "--output", str(harness), "/dev/stdin"],
                   input=HARNESS, text=True, check=True)
    units = [copy / unit.relative_to(ROOT) for unit in UNITS]
    sources = [str(harness), *(str(unit) for unit in units), *(str(path) for path in sorted(ZLIB.glob("*.c")))]
    out = directory / "harness"
    # (the stand-in cseries.h first; the units' own headers from their
    # rewritten folders; zlib's as it is)
    subprocess.run([cc, "-std=gnu11", "-O1", "-w", "-DZ_PREFIX", "-I", str(directory),
                    "-I", str(copy / HALO2.relative_to(ROOT)), "-I", str(copy / NATIVE.relative_to(ROOT)), "-I", str(ZLIB),
                    "-o", str(out), *sources, "-lpthread"], check=True)
    return out


def folder(variable):
    value = os.environ.get(variable)
    if not value:
        pytest.skip(f"{variable} is not set (a folder of Halo 2 maps)")
    path = Path(value)
    assert path.is_dir(), value
    return str(path) + "/"


def run(binary, *args):
    result = subprocess.run([str(binary), *args], capture_output=True, text=True, timeout=600)
    assert result.returncode == 0, result.stdout + result.stderr
    return result.stdout


def lines(text, *prefixes):
    return [line for line in text.splitlines() if line.startswith(prefixes)]


def same_element(a, b):
    """two elements' hex alike, word by word; a word that differs alike as a
    real within MapDiff's tolerance (tag_diff.py floats_equal: 1e-5 of the
    larger) - the two sets' files round a few places differently"""
    if a == b:
        return True
    a, b = bytes.fromhex(a), bytes.fromhex(b)
    if len(a) != len(b):
        return False
    for at in range(0, len(a) - len(a) % 4, 4):
        x, y = a[at:at + 4], b[at:at + 4]
        if x != y:
            (u,), (v,) = struct.unpack("<f", x), struct.unpack("<f", y)
            if math.isnan(u) or math.isnan(v) or abs(u - v) > 1e-5 * max(1.0, abs(u), abs(v)):
                return False
    return a[len(a) - len(a) % 4:] == b[len(b) - len(b) % 4:]


def placements_agree(x, m):
    """the block lines the same, their elements alike (same_element)"""
    xs, ms = lines(x, "block ", "element "), lines(m, "block ", "element ")
    if len(xs) != len(ms):
        return ["counts differ"]
    differ = []
    for a, b in zip(xs, ms):
        if a.startswith("block ") or a == b:
            if a != b:
                differ.append(a)
            continue
        ka, _, ha = a.rpartition(" ")
        kb, _, hb = b.rpartition(" ")
        if ka != kb or not same_element(ha, hb):
            differ.append(a)
    return differ


def test_pages(binary, tmp_path):
    assert "pages ok" in run(binary, "pages", str(tmp_path / "made.map"))


@pytest.mark.parametrize("variable", ["HALO_H2_XBOX_MAPS", "HALO_H2_MCC_MAPS"])
@pytest.mark.parametrize("name", MAPS)
def test_maps_in_place(binary, variable, name):
    maps = folder(variable)
    if not os.path.exists(maps + name + ".map"):
        pytest.skip(f"no {name}.map")
    text = run(binary, "map", maps, name)
    tags = dict(zip(*[iter(lines(text, "tags ")[0].split())] * 2))
    assert int(tags["with_data"]) > 100
    # (every tag with data here, byte for byte the make's reader's)
    assert tags["equal"] == tags["with_data"]
    assert lines(text, "netgame item ") and lines(text, "netgame flags: ")


@pytest.mark.parametrize("name", MAPS)
def test_the_sets_agree(binary, name):
    xbox, mcc = folder("HALO_H2_XBOX_MAPS"), folder("HALO_H2_MCC_MAPS")
    if not (os.path.exists(xbox + name + ".map") and os.path.exists(mcc + name + ".map")):
        pytest.skip(f"no {name}.map on both sets")
    x, m = run(binary, "map", xbox, name), run(binary, "map", mcc, name)
    # (the make's netgame lines, the same on both sets' files)
    assert lines(x, "netgame item ", "netgame flags: ") == lines(m, "netgame item ", "netgame flags: ")
    # (the placements MapDiff measured alike, element by element; Beaver
    # Creek's after the title update's words)
    assert placements_agree(x, m) == []
    # (the physics models, MCC's read through its layout)
    xp = {line.split()[1]: line for line in lines(x, "phmo ")}
    mp = {line.split()[1]: line for line in lines(m, "phmo ")}
    both = sorted(set(xp) & set(mp))
    assert both
    assert [n for n in both if xp[n] != mp[n]] == []
