"""Halo 3's tags read where they lie (port/common/native/game/native_tags.c,
port/linux/game/halo3/h3_tags.c, port/linux/game/halo2/h3_cache.c;
docs/halo3-native.md).

h3_cache.c, h3_x360.c, h3_tags.c and native_tags.c are compiled as they are,
with the port's zlib and small stand-ins for the game's headers, into a
harness that opens maps the way a level's make does.

Without maps: the name keys are checked against Halo 2's scheme (FNV-1a over
the group's four bytes and the lower-cased name, as h2_tag_map.c keys them),
and a small made-up tag table is checked (salts, groups and parents, blocks
and references that point outside the section).

With HALO_H3_MCC_MAPS (a folder of MCC's Halo 3 maps, version 13) and/or
HALO_H3_X360_MAPS (the 360's, version 11), each test map is opened and:
- the tag table agrees with the cache's own index, tag by tag (group,
  definition, name), every weapon is an item and an object by its parents,
  and every datum names its tag again (a wrong salt names none);
- MCC's: the section read in place is the same bytes as through the old
  block reader (HALO_H3_MAPPED_TAGS=0), all of it;
- the scenario's weapon placements read through the pointer views are the
  ones the make's reader gives (h3_cache_block and h3_cache_reference, the
  calls netgame_gather makes);
- with both folders, the 360's map and MCC's give the same weapon
  placements (palette names and positions), which the files agree on.
Without maps too: a made-up map shaped like one built with the Editing Kit
(no play tag's data, the zone's own layout at 0x1C, its pages' offsets the
file's) is opened and its page read, as one shaped like a stock map's.
A resource's fixed-up pointers are split as Halo 3 splits them: a type in
the top three bits, an offset in the low 29 (one past 256 MB keeps its type).
A made-up map's globals give the first-person arms (the player
representations' hands); with HALO_H3_MCC_MAPS, every stock map's are the
arms the weapons were made with by name.
Nothing is written; the maps are read in place. Skipped without the folders:
no map is fetched from anywhere."""
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HALO2 = ROOT / "port/linux/game/halo2"
HALO3 = ROOT / "port/linux/game/halo3"
NATIVE = ROOT / "port/common/native/game"
ZLIB = ROOT / "port/third_party/zlib"
# (Halo 2 mode's folder's files the units include)
REWRITTEN = {"h3_cache.c", "h3_cache.h", "h3_x360.c", "h3_x360.h", "h3_x360_tags.inc", "h3_x360_odst_tags.inc",
             "h2_heap.h", "h2_build_heap.h", "h3_map_variant.h", "h2_workshop_maps.h"}
UNITS = [HALO2 / "h3_cache.c", HALO2 / "h3_x360.c", HALO3 / "h3_tags.c", NATIVE / "native_tags.c"]
MAPS = ["guardian", "riverworld", "sandbox", "cyberdyne", "chill"]

CSERIES = r"""
#ifndef STAND_IN_CSERIES
#define STAND_IN_CSERIES
typedef unsigned char boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
#endif
"""

HARNESS = r"""
#include "cseries.h"
#include "h3_cache.h"
#include "h3_tags.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void platform_log(char const *format, ...)
{
	(void)format;
}

/* (h3_cache.c tells the map variant code a map was opened: no map variant here) */
void h3_map_variant_cache_opened(struct h3_cache *cache, char const *maps_directory)
{
	(void)cache;
	(void)maps_directory;
}

/* (h2_workshop_maps.c's: a map's shared files beside it, as outside an MCC
Workshop item) */
char const *h3_workshop_shared_folder(char const *map_folder, char const *file)
{
	(void)file;
	return map_folder;
}

static double now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static int failures;
#define CHECK(what, ok) do { if (!(ok)) { failures++; if (failures < 20) printf("FAIL %s\n", what); } } while (0)

static struct h3_cache *open_map(char const *dir, char const *name, int in_place, double *ms)
{
	char why[256] = "";
	double t0;
	struct h3_cache *cache;

	setenv("HALO_H3_MAPPED_TAGS", in_place ? "1" : "0", 1);
	t0 = now_ms();
	cache = h3_cache_open(dir, name, why, sizeof(why));
	if (ms)
		*ms = now_ms() - t0;
	if (!cache)
		printf("FAIL open %s: %s\n", name, why);
	return cache;
}

/* the table against the cache's own index, tag by tag */
static void table_check(struct h3_cache *cache)
{
	struct native_tags *tags = h3_cache_tags(cache);
	long i, with_data = 0, named = 0, weapons = 0;

	CHECK("a tag table", tags != NULL);
	if (!tags)
		return;
	CHECK("its count", tags->count == h3_cache_tag_count(cache));
	for (i = 0; i < tags->count; i++)
	{
		struct h3_cache_tag tag;
		boolean has = h3_cache_tag_get(cache, i, &tag);
		unsigned long datum = native_tag_datum(tags, i);

		CHECK("its data", has == (native_tag_get(tags, i) != NULL));
		if (has)
		{
			with_data++;
			CHECK("its group", native_tag_group(tags, i) == tag.group_tag);
			CHECK("its definition", (unsigned char const *)native_tag_get(tags, i) == tags->section + tag.address);
			CHECK("its definition by the cache", h3_cache_at(cache, tag.address, 4) == native_tag_get(tags, i) || !h3_cache_in_place(cache));
			CHECK("its datum", native_tag_index(tags, datum) == i);
			CHECK("a wrong salt", native_tag_index(tags, datum ^ 0x10000UL) == NONE);
			CHECK("try get", native_tag_try_get(tags, tag.group_tag, datum) == native_tag_get(tags, i));
			if (tag.group_tag == 'weap')
			{
				weapons++;
				CHECK("a weapon is an item", native_tag_is_group(tags, i, 'item'));
				CHECK("a weapon is an object", native_tag_is_group(tags, i, 'obje'));
				CHECK("a weapon is no vehicle", !native_tag_is_group(tags, i, 'vehi'));
				CHECK("try get by its parent", native_tag_try_get(tags, 'obje', datum) == native_tag_get(tags, i));
				CHECK("try get by another group", native_tag_try_get(tags, 'bipd', datum) == NULL);
			}
		}
		CHECK("its name", !strcmp(native_tag_name(tags, i), h3_cache_tag_name(cache, i)));
		if (native_tag_name(tags, i)[0])
			named++;
	}
	CHECK("the scenario", native_tag_find(tags, 'scnr', NULL) == h3_cache_find_tag(cache, 'scnr', NULL));
	CHECK("the globals", native_tag_find(tags, 'matg', NULL) == h3_cache_find_tag(cache, 'matg', NULL));
	/* the keys: each tag's own, and back */
	{
		long keyed = 0;

		for (i = 0; i < tags->count; i++)
		{
			unsigned long key = native_tag_index_key(tags, i);

			if (key == NATIVE_TAG_NO_KEY)
				continue;
			keyed++;
			CHECK("a key names its tag", native_tag_find_key(tags, key) == i);
		}
		printf("keys %ld duplicates %ld\n", keyed, tags->key_duplicates);
	}
	printf("tags %ld with_data %ld named %ld weapons %ld\n", tags->count, with_data, named, weapons);
}

/* the scenario's weapon placements: through the views, and through the
make's reader; printed for the 360/MCC comparison */
static void weapons_check(struct h3_cache *cache)
{
	struct native_tags *tags = h3_cache_tags(cache);
	long scenario = h3_cache_find_tag(cache, 'scnr', NULL), count = 0, palette_count = 0, old_count = 0, old_palette_count = 0, i;
	struct h3_cache_tag s;
	unsigned long old_elements = 0, old_palette = 0;
	unsigned char const *root, *elements, *palette;

	if (!tags || scenario == NONE || !h3_cache_tag_get(cache, scenario, &s))
	{
		CHECK("a scenario", 0);
		return;
	}
	root = native_tag_get(tags, scenario);
	elements = h3_tag_block(tags, root + 0x114, 0xA8, &count);
	palette = h3_tag_block(tags, root + 0x120, 0x10, &palette_count);
	h3_cache_block(cache, s.address + 0x114, 0xA8, &old_count, &old_elements);
	h3_cache_block(cache, s.address + 0x120, 0x10, &old_palette_count, &old_palette);
	CHECK("the placements' count", count == old_count && palette_count == old_palette_count);
	CHECK("the placements' place", !count || h3_tag_offset_of(tags, elements) == old_elements);
	for (i = 0; i < count; i++)
	{
		unsigned char const *e = h3_tag_block_element(tags, root + 0x114, i, 0xA8);
		short type = h3_tag_s16(e, 0);
		unsigned char const *p = h3_tag_block_element(tags, root + 0x120, type, 0x10);
		long tag = p ? h3_tag_reference(tags, p) : NONE;
		long old_tag = type >= 0 && type < old_palette_count ? h3_cache_reference(cache, old_palette + 0x10 * (unsigned long)type) : NONE;
		float x = h3_tag_real(e, 8), y = h3_tag_real(e, 12), z = h3_tag_real(e, 16);

		CHECK("a placement", e == elements + 0xA8 * (unsigned long)i);
		CHECK("its kind", tag == old_tag);
		CHECK("its place", x == h3_cache_readf(cache, old_elements + 0xA8 * (unsigned long)i + 8) &&
			y == h3_cache_readf(cache, old_elements + 0xA8 * (unsigned long)i + 12) &&
			z == h3_cache_readf(cache, old_elements + 0xA8 * (unsigned long)i + 16));
		printf("weapon %ld %s %.4f %.4f %.4f\n", i, tag == NONE ? "-" : h3_cache_tag_name(cache, tag), x, y, z);
	}
	/* (past the count, a block outside the section: none) */
	CHECK("past the count", h3_tag_block_element(tags, root + 0x114, count, 0xA8) == NULL);
	CHECK("outside the section", h3_tag_block(tags, tags->section + tags->section_size - 4, 4, NULL) == NULL);
	printf("weapons %ld palette %ld\n", count, palette_count);
}

/* MCC's: every byte of the section the same in place and through the blocks */
static void section_check(char const *dir, char const *name)
{
	struct h3_cache *a = open_map(dir, name, 1, NULL), *b = open_map(dir, name, 0, NULL);
	struct native_tags *tags = a ? h3_cache_tags(a) : NULL;
	static unsigned char x[0x10000], y[0x10000];
	unsigned long at, size, compared = 0;

	if (!a || !b || !tags)
	{
		CHECK("both opened", 0);
		return;
	}
	CHECK("in place", h3_cache_in_place(a) && !h3_cache_in_place(b));
	size = tags->section_size;
	for (at = 0; at < size; at += sizeof(x))
	{
		unsigned long n = size - at < sizeof(x) ? size - at : sizeof(x);

		CHECK("read in place", h3_cache_read(a, at, n, x));
		CHECK("read by the blocks", h3_cache_read(b, at, n, y));
		CHECK("the same bytes", !memcmp(x, y, n));
		CHECK("the same at", !memcmp(h3_cache_at(a, at, n), h3_cache_at(b, at, n), n));
		CHECK("the same word", h3_cache_read32(a, at) == h3_cache_read32(b, at));
		compared += n;
	}
	CHECK("past the end", !h3_cache_at(a, size - 2, 4) && !h3_cache_at(b, size - 2, 4));
	printf("section_equal %lu of %lu\n", compared, size);
	h3_cache_close(a);
	h3_cache_close(b);
}

/* a made-up table: salts, parents, blocks pointing outside */
static void made_check(void)
{
	static unsigned char section[0x1000];
	struct native_tags tags;
	struct native_tag_pointer_rule rule = { 0x10000ULL, 2 };
	unsigned char *root = section + 0x100;

	CHECK("begun", native_tags_begin(&tags, section, sizeof(section), &rule, 3));
	tags.instances[1].group_tags[0] = 'weap';
	tags.instances[1].group_tags[1] = 'item';
	tags.instances[1].group_tags[2] = 'obje';
	tags.instances[1].salt = 0xE2A1;
	tags.instances[1].offset = 0x100;
	/* a block of 2 at 0x200: pointer (0x10000 + 0x200) / 4 */
	root[0] = 2;
	root[4] = (unsigned char)(((0x10000 + 0x200) >> 2) & 0xFF);
	root[5] = (unsigned char)(((0x10000 + 0x200) >> 2) >> 8);
	/* a block of 2 past the end */
	root[0x10] = 2;
	root[0x14] = 0xFF;
	root[0x15] = (unsigned char)(((0x10000 + 0xFF8) >> 2) >> 8);
	root[0x14] = (unsigned char)(((0x10000 + 0xFF8) >> 2) & 0xFF);
	CHECK("tag_get", native_tag_get(&tags, 1) == root);
	CHECK("tag_get none", native_tag_get(&tags, 0) == NULL && native_tag_get(&tags, 5) == NULL && native_tag_get(&tags, NONE) == NULL);
	CHECK("try get", native_tag_try_get(&tags, 'item', 0xE2A10001UL) == root);
	CHECK("try get, salt", native_tag_try_get(&tags, 'item', 0xE2A20001UL) == NULL);
	CHECK("try get, group", native_tag_try_get(&tags, 'vehi', 0xE2A10001UL) == NULL);
	CHECK("try get, any", native_tag_try_get(&tags, 0xFFFFFFFFUL, 0xE2A10001UL) == root);
	CHECK("block", h3_tag_block_element(&tags, root, 1, 0x10) == section + 0x210);
	CHECK("block past", h3_tag_block_element(&tags, root, 2, 0x10) == NULL);
	CHECK("block outside", h3_tag_block(&tags, root + 0x10, 0x10, NULL) == NULL);
	CHECK("a field outside", h3_tag_block(&tags, section + sizeof(section) - 8, 4, NULL) == NULL);
	native_tags_end(&tags);
	printf("made ok\n");
}

int main(int argc, char **argv)
{
	if (argc == 4 && !strcmp(argv[1], "key"))
	{
		unsigned long group = strtoul(argv[2], NULL, 0);

		printf("%08lx %08lx\n", native_tag_key(group, argv[3]), native_tag_key_again(native_tag_key(group, argv[3]), 1));
		return 0;
	}
	if (argc == 2 && !strcmp(argv[1], "made"))
		made_check();
	if (argc == 4 && !strcmp(argv[1], "map"))
	{
		double ms = 0;
		struct h3_cache *cache = open_map(argv[2], argv[3], 1, &ms);

		if (cache)
		{
			printf("open %.1f ms in_place %d x360 %d\n", ms, (int)h3_cache_in_place(cache), (int)h3_cache_is_x360(cache));
			table_check(cache);
			weapons_check(cache);
			h3_cache_close(cache);
		}
	}
	/* a page's bytes: "page" dir name page offset size, printed in hex */
	if (argc == 7 && !strcmp(argv[1], "page"))
	{
		char why[256] = "";
		struct h3_cache *cache = h3_cache_open(argv[2], argv[3], why, sizeof(why));
		unsigned long size = strtoul(argv[6], NULL, 0), k;
		unsigned char *out = malloc(size + 1);

		if (!cache)
			printf("refused %s\n", why);
		else if (!out || !h3_cache_page_range_read(cache, strtol(argv[4], NULL, 0), strtoul(argv[5], NULL, 0), size, out))
			printf("unread\n");
		else
		{
			printf("page ");
			for (k = 0; k < size; k++)
				printf("%02x", out[k]);
			printf("\n");
		}
		free(out);
		h3_cache_close(cache);
	}
	/* the pages in shared files checked: "check" dir name */
	if (argc == 4 && !strcmp(argv[1], "check"))
	{
		char why[256] = "";
		struct h3_cache *cache = h3_cache_open(argv[2], argv[3], why, sizeof(why));
		struct h3_cache_shared_check check;

		if (!cache)
			printf("refused %s\n", why);
		else
		{
			h3_cache_shared_pages_check(cache, &check);
			printf("check shared %ld stored %ld sampled %ld failed %ld zone %d sectioned %d\n", check.shared_pages,
				check.stored_pages, check.sampled, check.failed, (int)check.zone_layout, (int)check.stored_in_sectioned);
			h3_cache_close(cache);
		}
	}
	if (argc == 4 && !strcmp(argv[1], "section"))
		section_check(argv[2], argv[3]);
	/* a resource control's fixed-up words read as pointers: "fixup" word...,
	each printed "fixup <word> <ok> <kind> <offset>" (a control of 0x40 bytes) */
	if (argc >= 3 && !strcmp(argv[1], "fixup"))
	{
		static unsigned char control[0x40];
		struct h3_resource resource;
		int k;

		memset(&resource, 0, sizeof(resource));
		resource.control = control;
		resource.control_size = sizeof(control);
		for (k = 2; k < argc; k++)
		{
			unsigned long word = strtoul(argv[k], NULL, 0), kind = 0, target = 0;
			boolean ok;

			control[0] = (unsigned char)word;
			control[1] = (unsigned char)(word >> 8);
			control[2] = (unsigned char)(word >> 16);
			control[3] = (unsigned char)(word >> 24);
			ok = h3_resource_pointer(&resource, 0, &kind, &target);
			printf("fixup %08lx %d %lu %08lx\n", word, (int)ok, ok ? kind : 0, ok ? target : 0);
		}
	}
	/* the globals' player representations' hands: "hands" dir name n...,
	each printed "hands <n> <tag> <its name>" */
	if (argc >= 5 && !strcmp(argv[1], "hands"))
	{
		char why[256] = "";
		struct h3_cache *cache = h3_cache_open(argv[2], argv[3], why, sizeof(why));
		int k;

		if (!cache)
			printf("refused %s\n", why);
		for (k = 4; cache && k < argc; k++)
		{
			long hands = h3_cache_player_hands(cache, strtol(argv[k], NULL, 0));

			printf("hands %s %ld %s\n", argv[k], hands, hands == NONE ? "-" : h3_cache_tag_name(cache, hands));
		}
		h3_cache_close(cache);
	}
	/* damaged maps: each opened, if it opens at all, and closed, without a
	read or a write outside what the file holds */
	if (argc >= 4 && !strcmp(argv[1], "damaged"))
	{
		int k, opened = 0;

		for (k = 3; k < argc; k++)
		{
			char why[256] = "";
			struct h3_cache *cache = h3_cache_open(argv[2], argv[k], why, sizeof(why));

			if (cache)
			{
				opened++;
				h3_cache_close(cache);
			}
		}
		printf("damaged %d of %d opened\n", opened, argc - 3);
	}
	printf("failures %d\n", failures);
	return failures ? 1 : 0;
}
"""


def h2_key(group: int, name: str) -> int:
    """h2_tag_map.c's h2_tag_map_hash, as #4372 keys Halo 2's tags"""
    value = 2166136261
    for i in (3, 2, 1, 0):
        value = ((value ^ ((group >> (8 * i)) & 0xFF)) * 16777619) & 0xFFFFFFFF
    for c in name.encode():
        if 65 <= c <= 90:
            c += 32
        value = ((value ^ c) * 16777619) & 0xFFFFFFFF
    return 1 if value in (0, 0xFFFFFFFF) else value


def build(tmp_path_factory, flags=()):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    directory = tmp_path_factory.mktemp("h3_native_tags")
    # (the units as the 64-bit builds compile them: rewritten so that `long`
    # keeps its 32 bits, tools/lp64_rewrite.py, in their own folders' places)
    copy = directory / "lp64"
    for folder_path in (HALO2, HALO3, NATIVE):
        for path in sorted(folder_path.iterdir()):
            if path.suffix in (".c", ".h", ".inc") and (path.name in REWRITTEN or folder_path != HALO2):
                out = copy / path.relative_to(ROOT)
                out.parent.mkdir(parents=True, exist_ok=True)
                subprocess.run([sys.executable, str(ROOT / "tools/lp64_rewrite.py"), "--output", str(out), str(path)], check=True)
    # (their includes of ../../../third_party: the port's own, as it is)
    (copy / "port/third_party").symlink_to(ROOT / "port/third_party", target_is_directory=True)
    (directory / "cseries.h").write_text(CSERIES)
    subprocess.run([sys.executable, str(ROOT / "tools/lp64_rewrite.py"), "--output", str(directory / "harness.c"), "/dev/stdin"],
                   input=HARNESS, text=True, check=True)
    units = [copy / unit.relative_to(ROOT) for unit in UNITS]
    sources = [str(directory / "harness.c"), *(str(unit) for unit in units),
               *(str(path) for path in sorted(ZLIB.glob("*.c")))]
    out = directory / "harness"
    # (the stand-in cseries.h first; the units' own headers from their
    # rewritten folders; zlib's as it is)
    subprocess.run([cc, "-std=gnu11", "-O1", "-w", "-DZ_PREFIX", *flags, "-I", str(directory),
                    "-I", str(copy / HALO2.relative_to(ROOT)), "-I", str(copy / HALO3.relative_to(ROOT)), "-I", str(ZLIB), "-o", str(out), *sources, "-lpthread"], check=True)
    return out


@pytest.fixture(scope="module")
def binary(tmp_path_factory):
    return build(tmp_path_factory)


@pytest.fixture(scope="module")
def checked_binary(tmp_path_factory):
    """the harness with AddressSanitizer, where the compiler has it"""
    try:
        return build(tmp_path_factory, ("-g", "-fsanitize=address,undefined", "-fno-sanitize=alignment",
                                        "-fno-sanitize-recover=undefined"))
    except subprocess.CalledProcessError:
        pytest.skip("no AddressSanitizer here")


def folder(variable):
    value = os.environ.get(variable)
    if not value:
        pytest.skip(f"{variable} is not set (a folder of Halo 3 maps)")
    path = Path(value)
    assert path.is_dir(), value
    return str(path) + "/"


def run(binary, *args):
    result = subprocess.run([str(binary), *args], capture_output=True, text=True, timeout=600)
    assert result.returncode == 0, result.stdout + result.stderr
    return result.stdout


@pytest.mark.parametrize("group,name", [
    (0x77656170, "objects\\weapons\\rifle\\assault_rifle\\assault_rifle"),
    (0x76656869, "Objects\\Vehicles\\Warthog\\Warthog"),
    (0x73636E72, "levels\\multi\\guardian\\guardian"),
    (0x6D617467, "globals\\globals"),
    (0x62697064, ""),
])
def test_keys_are_halo_2s(binary, group, name):
    key, again = run(binary, "key", str(group), name).split()
    assert int(key, 16) == h2_key(group, name)
    # (a second tag of one group and name: keyed again with "#1", as h2_tag_map.c does)
    assert int(again, 16) == h2_key(h2_key(group, name), "#1")


def test_a_made_table(binary):
    assert "made ok" in run(binary, "made")


def placements(text):
    return [line.split(" ", 2)[2] for line in text.splitlines() if line.startswith("weapon ")]


@pytest.mark.parametrize("name", MAPS)
def test_mcc_maps_in_place(binary, name):
    maps = folder("HALO_H3_MCC_MAPS")
    if not os.path.exists(maps + name + ".map"):
        pytest.skip(f"no {name}.map")
    text = run(binary, "map", maps, name)
    assert "in_place 1" in text
    counts = dict(line.split(" ", 1) for line in text.splitlines() if line.startswith(("tags ", "weapons ")))
    assert int(counts["tags"].split()[0]) > 1000
    assert int(counts["weapons"].split()[0]) > 0
    assert "section_equal" in run(binary, "section", maps, name)


@pytest.mark.parametrize("name", [m for m in MAPS if m != "sandbox"])
def test_x360_maps_in_place(binary, name):
    maps = folder("HALO_H3_X360_MAPS")
    if not os.path.exists(maps + name + ".map"):
        pytest.skip(f"no {name}.map")
    text = run(binary, "map", maps, name)
    assert "x360 1" in text
    mcc = os.environ.get("HALO_H3_MCC_MAPS")
    if mcc and os.path.exists(os.path.join(mcc, name + ".map")):
        # (the files agree on the weapon placements: their palette's tags and places)
        assert placements(text) == placements(run(binary, "map", str(Path(mcc)) + "/", name))


def test_mcc_maps_shared_pages_check_clean(binary):
    """every stock MCC multiplayer map's pages in shared files read cleanly
    against MCC's own shared.map: the Workshop check refuses none of them"""
    maps = folder("HALO_H3_MCC_MAPS")
    names = sorted(p.stem for p in Path(maps).glob("*.map") if p.stem not in ("shared", "campaign", "mainmenu"))
    if not names:
        pytest.skip("no maps")
    for name in names:
        text = run(binary, "check", maps, name)
        assert re.search(r"check shared \d+ stored \d+ sampled \d+ failed 0 zone 0 sectioned 0", text), (name, text)


def damaged_maps(directory: Path):
    """made-up maps whose headers and tables lie: MCC's and the Xbox 360's
    headers with their signatures right and every other word of the header
    random, small, large or past the file; files cut short; nothing at all"""
    import random
    rng = random.Random(4372)
    names = []

    def write(name, data):
        (directory / (name + ".map")).write_bytes(bytes(data))
        names.append(name)

    write("empty", b"")
    write("short", b"daeh" + bytes(100))
    for k in range(120):
        x360 = k % 2 == 1
        header_size = 0x3000 if x360 else 0x4000
        size = header_size + rng.choice([0, 0x10, 0x1000, 0x20000])
        data = bytearray(rng.getrandbits(8) for _ in range(size))
        for at in range(0, header_size, 4):
            pick = rng.random()
            if pick < 0.3:
                word = 0
            elif pick < 0.5:
                word = rng.choice([0xFFFFFFFF, 0xFFFFFFFC, 0x7FFFFFFF, 0x80000000, size, size - 4, size + 4, 0x4000])
            elif pick < 0.7:
                word = rng.randrange(0, size + 1)
            else:
                continue
            data[at:at + 4] = word.to_bytes(4, "big" if x360 else "little")
        endian = "big" if x360 else "little"
        data[0:4] = 0x68656164.to_bytes(4, endian)
        data[4:8] = (11 if x360 else 13).to_bytes(4, endian)
        data[header_size - 4:header_size] = 0x666F6F74.to_bytes(4, endian)
        write(f"lies{k}", data)
        # (and the same cut short)
        write(f"cut{k}", data[:rng.randrange(8, len(data))])
    return names


def test_damaged_maps_read_nothing_outside(checked_binary, tmp_path):
    """a map that lies in its header and tables is refused or read inside
    its bytes alone (AddressSanitizer stops the harness at the first read
    outside), never followed past the file"""
    names = damaged_maps(tmp_path)
    text = run(checked_binary, "damaged", str(tmp_path) + "/", *names)
    assert "failures 0" in text
    assert f"of {len(names)} opened" in text


def layout_map(path: Path, play: bool, page_at: int, payload: bytes):
    """a made-up MCC Halo 3 map, synthetic bytes alone: two tags, zone and
    play; play=True: the play tag holds the layout (a stock map's: the page's
    offset in the resource section), else the play tag has no data and the
    zone holds the layout at 0x1C (an Editing Kit map's: the page's offset the
    file's). Its one page is payload, raw deflate, at page_at"""
    import struct
    import zlib
    packer = zlib.compressobj(9, zlib.DEFLATED, -15)
    packed = packer.compress(payload) + packer.flush()
    debug_at, resource_at, tags_at, tags_size = 0x4000, 0x5000, 0x6000, 0x1000
    base = 0x50000000
    data = bytearray(tags_at + tags_size)

    def put(at, fmt, *values):
        struct.pack_into("<" + fmt, data, at, *values)

    def pointer(address):
        return (base + address) >> 2

    def block(at, count, address):
        put(tags_at + at, "II", count, pointer(address) if count else 0)

    put(0, "4sI", b"daeh", 13)
    put(0x3FFC, "4s", b"toof")
    put(0x18, "h", 1)
    data[0xC0:0xC4] = b"made"
    # (no names, no string ids; one string set, of none)
    put(0x20, "IIII", 0, debug_at, 0, debug_at)
    put(0x30, "IIII", 0, debug_at, 0, debug_at)
    put(0x40, "II", 1, debug_at)
    put(0x2E0, "QQ", base, base)
    # (the sections: debug, resource, tag; their masks 0, so addresses are offsets)
    put(0x4DC, "IIIIII", debug_at, 0x100, resource_at, 0x1000, tags_at, tags_size)
    # the index: two groups, two tags
    put(tags_at, "IIQIIQ", 2, 0, base + 0x40, 2, 0, base + 0x80)
    put(tags_at + 0x40, "4s", b"enoz")
    put(tags_at + 0x50, "4s", b"yalp")
    put(tags_at + 0x80, "hHI", 0, 0xE000, pointer(0x200))
    put(tags_at + 0x88, "hHI", 1, 0xE001, pointer(0x500) if play else 0)
    layout = 0x500 if play else 0x200 + 0x1C
    # (the layout: the pages at 0x18, the locations at 0x3C)
    block(layout + 0x18, 1, 0x600)
    block(layout + 0x3C, 1, 0x700)
    # the zone: one resource at 0x64, the info's size at 0x148 and pointer at 0x154
    block(0x200 + 0x64, 1, 0x800)
    put(tags_at + 0x200 + 0x148, "I", 0x10)
    put(tags_at + 0x200 + 0x154, "I", pointer(0x900))
    # the page: the map's own (-1), its offset, its sizes
    put(tags_at + 0x600 + 4, "hHIII", -1, 0, page_at, len(packed), len(payload))
    put(tags_at + 0x700, "hhII", 0, -1, 0, 0)
    file_at = page_at if not play else resource_at + page_at
    if file_at + len(packed) <= resource_at + 0x1000:
        data[file_at:file_at + len(packed)] = packed
    path.write_bytes(bytes(data))


PAYLOAD = bytes((7 * i + 3) & 0xFF for i in range(0x80))


@pytest.mark.parametrize("play,page_at", [(True, 0x100), (False, 0x5100)])
def test_a_made_layout_opens(binary, tmp_path, play, page_at):
    """the play tag's layout (a stock map's) and the zone's (an Editing Kit
    map's) open alike, and the page reads back its bytes"""
    layout_map(tmp_path / "made.map", play, page_at, PAYLOAD)
    text = run(binary, "page", str(tmp_path) + "/", "made", "0", "0x10", "0x40")
    assert f"page {PAYLOAD[0x10:0x50].hex()}" in text, text


@pytest.mark.parametrize("page_at", [0x100, 0x4FF0, 0x5FF0, 0x6000, 0xFFFFFFF0])
def test_a_made_layout_keeps_its_pages_inside(checked_binary, tmp_path, page_at):
    """the zone's layout: a page's file offset before the resource section,
    or running past its end, is refused (nothing read outside the file)"""
    layout_map(tmp_path / "made.map", False, page_at, PAYLOAD)
    text = run(checked_binary, "page", str(tmp_path) + "/", "made", "0", "0", "0x40")
    assert "unread" in text, text


def shared_map(path: Path, sections: bool, data_at: int, data: bytes, size: int):
    """a made-up shared.map: a header alone and data at file offset data_at;
    with sections, MCC's layout (its resource section from 0x5000 to the
    end), else an all-zero section table (the survey's Ultimate Smash and
    Joust)"""
    import struct
    out = bytearray(size)
    struct.pack_into("<4sI", out, 0, b"daeh", 13)
    struct.pack_into("<4s", out, 0x3FFC, b"toof")
    if sections:
        struct.pack_into("<IIIIII", out, 0x4DC, 0x4000, 0x100, 0x5000, size - 0x5000, 0, 0)
    out[data_at:data_at + len(data)] = data
    path.write_bytes(bytes(out))


def shared_page_map(path: Path, play: bool, page_at: int, packed: int, size: int, codec: int):
    """a made-up MCC Halo 3 map (as layout_map) whose one page is in shared
    file 0, maps\\shared.map: at page_at, packed and size bytes, codec index
    codec (-1: none, stored)"""
    import struct
    debug_at, resource_at, tags_at, tags_size = 0x4000, 0x5000, 0x6000, 0x1000
    base = 0x50000000
    data = bytearray(tags_at + tags_size)

    def put(at, fmt, *values):
        struct.pack_into("<" + fmt, data, at, *values)

    def pointer(address):
        return (base + address) >> 2

    def block(at, count, address):
        put(tags_at + at, "II", count, pointer(address) if count else 0)

    put(0, "4sI", b"daeh", 13)
    put(0x3FFC, "4s", b"toof")
    put(0x18, "h", 1)
    data[0xC0:0xC4] = b"made"
    put(0x20, "IIII", 0, debug_at, 0, debug_at)
    put(0x30, "IIII", 0, debug_at, 0, debug_at)
    put(0x40, "II", 1, debug_at)
    put(0x2E0, "QQ", base, base)
    put(0x4DC, "IIIIII", debug_at, 0x100, resource_at, 0x1000, tags_at, tags_size)
    put(tags_at, "IIQIIQ", 2, 0, base + 0x40, 2, 0, base + 0x80)
    put(tags_at + 0x40, "4s", b"enoz")
    put(tags_at + 0x50, "4s", b"yalp")
    put(tags_at + 0x80, "hHI", 0, 0xE000, pointer(0x200))
    put(tags_at + 0x88, "hHI", 1, 0xE001, pointer(0x500) if play else 0)
    layout = 0x500 if play else 0x200 + 0x1C
    block(layout + 0x0C, 1, 0xA00)
    block(layout + 0x18, 1, 0x600)
    block(layout + 0x3C, 1, 0x700)
    block(0x200 + 0x64, 1, 0x800)
    put(tags_at + 0x200 + 0x148, "I", 0x10)
    put(tags_at + 0x200 + 0x154, "I", pointer(0x900))
    data[tags_at + 0xA00:tags_at + 0xA00 + 15] = b"maps\\shared.map"
    put(tags_at + 0x600 + 3, "bhHIII", codec, 0, 0, page_at, packed, size)
    put(tags_at + 0x700, "hhII", 0, -1, 0, 0)
    path.write_bytes(bytes(data))


def test_stored_shared_pages_read_in_their_file(binary, tmp_path):
    """an Editing Kit map whose page is stored (codec -1) in its own
    shared.map, whose section table is all zero: read at its offset past
    the header (0x4000), inside that file, and the check finds nothing wrong"""
    shared_map(tmp_path / "shared.map", False, 0x9000, PAYLOAD, 0xA000)
    shared_page_map(tmp_path / "made.map", False, 0x5000, len(PAYLOAD), len(PAYLOAD), -1)
    text = run(binary, "page", str(tmp_path) + "/", "made", "0", "0x10", "0x40")
    assert f"page {PAYLOAD[0x10:0x50].hex()}" in text, text
    text = run(binary, "check", str(tmp_path) + "/", "made")
    assert "check shared 1 stored 1 sampled 1 failed 0 zone 1 sectioned 0" in text, text


@pytest.mark.parametrize("page_at,packed,size", [
    (0x5FF0, 0x80, 0x80),     # (past the shared file's end)
    (0xFFFFFFF0, 0x80, 0x80), # (an offset that wraps)
    (0x5000, 0x40, 0x80),     # (stored, but its packed size isn't its size)
])
def test_stored_shared_pages_stay_inside(checked_binary, tmp_path, page_at, packed, size):
    """a stored page that would read outside its shared file, or whose sizes
    disagree, is not read, and the check counts it as failed"""
    shared_map(tmp_path / "shared.map", False, 0x9000, PAYLOAD, 0xA000)
    shared_page_map(tmp_path / "made.map", False, page_at, packed, size, -1)
    text = run(checked_binary, "page", str(tmp_path) + "/", "made", "0", "0", "0x40")
    assert "unread" in text, text
    text = run(checked_binary, "check", str(tmp_path) + "/", "made")
    assert "sampled 1 failed 1" in text, text


def test_stored_shared_page_counts_from_the_header_end(binary, tmp_path):
    """a stored page's offset 0 is the byte after the header, never the
    header (Joust's maps keep 4-byte pages at 0 and 0x58000: the 1-pixel
    bitmaps at file offsets 0x4000 and 0x5C000)"""
    shared_map(tmp_path / "shared.map", False, 0x4000, PAYLOAD, 0xA000)
    shared_page_map(tmp_path / "made.map", False, 0, len(PAYLOAD), len(PAYLOAD), -1)
    text = run(binary, "page", str(tmp_path) + "/", "made", "0", "0", "0x40")
    assert f"page {PAYLOAD[:0x40].hex()}" in text, text


def test_stored_page_in_mccs_layout_is_flagged(binary, tmp_path):
    """a stored page at a file offset in a shared file that has a section
    table (MCC's own shared.map) can't be told right: the check says so"""
    shared_map(tmp_path / "shared.map", True, 0x9000, PAYLOAD, 0xA000)
    shared_page_map(tmp_path / "made.map", False, 0x9000, len(PAYLOAD), len(PAYLOAD), -1)
    text = run(binary, "check", str(tmp_path) + "/", "made")
    assert "failed 0 zone 1 sectioned 1" in text, text


@pytest.mark.parametrize("right", [True, False])
def test_shared_pages_checked_against_their_shared_map(binary, tmp_path, right):
    """the play tag's layout (a stock or B map's): a compressed page in
    shared.map inflates on the shared.map it was made for, and fails on
    another (the check's \"made for a different shared.map\")"""
    import zlib
    packer = zlib.compressobj(9, zlib.DEFLATED, -15)
    packed = packer.compress(PAYLOAD * 64) + packer.flush()
    other = bytes((11 * i + 5) & 0xFF for i in range(len(packed)))
    shared_map(tmp_path / "shared.map", True, 0x5000 + 0x100, packed if right else other, 0x8000)
    shared_page_map(tmp_path / "made.map", True, 0x100, len(packed), len(PAYLOAD) * 64, 0)
    text = run(binary, "check", str(tmp_path) + "/", "made")
    assert f"check shared 1 stored 0 sampled 1 failed {0 if right else 1} zone 0" in text, text


@pytest.mark.parametrize("word,ok,kind,offset", [
    (0x20000010, 1, 2, 0x10),        # (the control: type 1)
    (0x40000100, 1, 4, 0x100),       # (the page's data: type 2)
    (0x60000200, 1, 6, 0x200),       # (the optional page's: type 3)
    (0x54EC4178, 1, 4, 0x14EC4178),  # (Koi Swamp's first index buffer: the page's data at 335 MB)
    (0x5FFFFFFF, 1, 4, 0x1FFFFFFF),  # (the page's data, its last offset)
    (0x7FFFFFF0, 1, 6, 0x1FFFFFF0),  # (the optional page's, past 256 MB)
    (0x00000010, 0, 0, 0),           # (a value, type 0: no pointer)
    (0x20000040, 0, 0, 0),           # (the control, at its end)
    (0x30000010, 0, 0, 0),           # (the control at 256 MB: past it)
])
def test_resource_fixups_split_three_bits_and_29(binary, word, ok, kind, offset):
    """a resource's fixed-up pointer is its type in the top three bits and
    its offset in the low 29, as Halo 3 splits it (Aaron Summers'
    (summers-aaron) Halo 3 decomp, commit f0728e3:
    get_permanent_resource_root_address, e_tag_resource_fixup_type); kinds
    2, 4 and 6 are those types doubled. An offset past 256 MB keeps its
    type: Koi Swamp's index buffers lie there"""
    text = run(binary, "fixup", hex(word))
    assert f"fixup {word:08x} {ok} {kind} {offset:08x}" in text, text


def globals_map(path: Path, representations):
    """a made-up MCC Halo 3 map (as layout_map, the play tag's layout) with
    globals and two render models: the globals' player representations at
    0x440, 0x5C each, each element's hands reference at 8 - representations
    a list of (group, tag index) for its hands, tag index -1 for none. Tags:
    0 zone, 1 play, 2 globals, 3 a render model with data, 4 one without"""
    import struct
    debug_at, resource_at, tags_at, tags_size = 0x4000, 0x5000, 0x6000, 0x1000
    base = 0x50000000
    data = bytearray(tags_at + tags_size)

    def put(at, fmt, *values):
        struct.pack_into("<" + fmt, data, at, *values)

    def pointer(address):
        return (base + address) >> 2

    def block(at, count, address):
        put(tags_at + at, "II", count, pointer(address) if count else 0)

    put(0, "4sI", b"daeh", 13)
    put(0x3FFC, "4s", b"toof")
    put(0x18, "h", 1)
    data[0xC0:0xC4] = b"made"
    put(0x20, "IIII", 0, debug_at, 0, debug_at)
    put(0x30, "IIII", 0, debug_at, 0, debug_at)
    put(0x40, "II", 1, debug_at)
    put(0x2E0, "QQ", base, base)
    put(0x4DC, "IIIIII", debug_at, 0x100, resource_at, 0x1000, tags_at, tags_size)
    # the index: four groups, five tags
    put(tags_at, "IIQIIQ", 4, 0, base + 0x40, 5, 0, base + 0x80)
    for k, group in enumerate((b"enoz", b"yalp", b"gtam", b"edom")):
        put(tags_at + 0x40 + 0x10 * k, "4s", group)
    for k, (group, address) in enumerate(((0, 0x200), (1, 0x500), (2, 0xB00), (3, 0xC00), (3, 0))):
        put(tags_at + 0x80 + 8 * k, "hHI", group, 0xE000 + k, pointer(address) if address else 0)
    block(0x500 + 0x18, 1, 0x600)
    block(0x500 + 0x3C, 1, 0x700)
    block(0x200 + 0x64, 1, 0x800)
    put(tags_at + 0x200 + 0x148, "I", 0x10)
    put(tags_at + 0x200 + 0x154, "I", pointer(0x900))
    put(tags_at + 0x600 + 4, "hHIII", -1, 0, 0x100, 0x10, 0x10)
    put(tags_at + 0x700, "hhII", 0, -1, 0, 0)
    # the globals' representations
    block(0xB00 + 0x440, len(representations), 0xD00)
    for k, (group, tag) in enumerate(representations):
        at = tags_at + 0xD00 + 0x5C * k + 8
        put(at, "4sIII", group[::-1], 0, 0, 0xFFFFFFFF if tag < 0 else ((0xE000 + tag) << 16) | tag)
    path.write_bytes(bytes(data))


def test_player_hands_from_the_globals(binary, tmp_path):
    """the first-person arms are the globals' player representation's hands,
    as Halo 3 attaches a first-person weapon (Aaron Summers' (summers-aaron)
    Halo 3 decomp, commit f0728e3: first_person_weapon_attach,
    game_get_player_character_type: a multiplayer Spartan 2, an Elite 3).
    None where the representation has no hands, its hands are no render
    model or aren't in the map, or the block has no such element"""
    globals_map(tmp_path / "made.map", [(b"mode", -1), (b"mode", -1), (b"mode", 3), (b"mode", 4), (b"zone", 0)])
    text = run(binary, "hands", str(tmp_path) + "/", "made", "2", "0", "3", "4", "5", "-1")
    assert "hands 2 3 " in text, text
    for n in ("0", "3", "4", "5", "-1"):
        assert f"hands {n} -1 -" in text, text


def test_mcc_maps_player_hands_are_the_stock_arms(binary):
    """on every stock MCC multiplayer map the globals' Spartan and Elite
    hands are the arms the weapons were made with before, by name: no stock
    map's first person changes"""
    maps = folder("HALO_H3_MCC_MAPS")
    import struct

    def multiplayer(path):
        # (the header's scenario type at 0x18: 1 for a multiplayer level; the
        # campaign's levels, 0, have no multiplayer representations)
        with open(path, "rb") as file:
            header = file.read(0x1A)
        return len(header) == 0x1A and struct.unpack_from("<h", header, 0x18)[0] == 1

    names = sorted(p.stem for p in Path(maps).glob("*.map") if multiplayer(p))
    if not names:
        pytest.skip("no maps")
    for name in names:
        text = run(binary, "hands", maps, name, "2", "3")
        assert "hands 2 " in text and "objects\\characters\\masterchief\\mp_masterchief\\fp\\fp" in text, (name, text)
        assert "objects\\characters\\elite\\mp_elite\\fp\\fp" in text, (name, text)
