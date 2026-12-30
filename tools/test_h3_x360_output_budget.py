"""The Xbox 360 map reader rebuilds a map's tag section in another layout
(port/linux/game/halo2/h3_x360.c: h3x_translate). Each block of a map made
by the tools is its own bytes of the section, or bytes several tags share,
so the output is about the input's size. Nothing stops a file's blocks from
all pointing at the same bytes, though: with a copy made for every
reference each level of blocks multiplied the output, and such a file grew
it to the 2 GB limit before it was refused.

A block (and a data) that several references share is translated once, and
the output has a budget of four times the section plus 16 MB; past it the
map is refused at once.

h3_x360.c is compiled as it is, with small stand-ins for the game's headers
and a counted realloc, and given a section whose every block points at the
same bytes: 4096 elements each, which come to less than the budget once
each is translated a single time, and 16384 each, which do not. With
HALO_H3_X360_MAPS set to a folder of the 360's maps, each map's own section
is translated too, and must come out smaller than it went in (skipped
without it: nothing is read from the internet)."""
import os
import shutil
import struct
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
UNIT = ROOT / "port/linux/game/halo2/h3_x360.c"

CSERIES = r"""
#ifndef STAND_IN_CSERIES
#define STAND_IN_CSERIES
typedef unsigned char boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
#endif
"""

# (h3_x360.c includes this after it undefines the game's allocator: the
# stand-in counts the most the output was ever grown to)
HEAP = r"""
#ifndef STAND_IN_HEAP
#define STAND_IN_HEAP
#include <stdlib.h>
static unsigned long largest_request;
static void *counted_realloc(void *pointer, size_t size)
{
	if (size > largest_request)
		largest_request = (unsigned long)size;
	return realloc(pointer, size);
}
static void *counted_calloc(size_t count, size_t size)
{
	if (count * size > largest_request)
		largest_request = (unsigned long)(count * size);
	return calloc(count, size);
}
#endif
#define realloc counted_realloc
#define calloc counted_calloc
/* (the make's scratch, which the output is taken from on a console: the same counted heap here) */
#define h2_heap_scratch_malloc(size) counted_realloc(NULL, size)
#define h2_heap_scratch_calloc(count, size) counted_calloc(count, size)
"""

HARNESS = r"""
#include "h3_x360.c"
#undef realloc
#undef calloc
#include <time.h>

/* a file's tag section (argv: path, offset, size, virtual base, index
address), or one made here whose every block points at the same bytes
(argv: the high byte of each word's low half - 0x10 without it) */
int main(int argc, char **argv)
{
	struct h3x_section section;
	char why[128] = "";
	unsigned char *tags;
	unsigned long size, base, index;
	boolean translated;

	if (argc == 6)
	{
		FILE *file = fopen(argv[1], "rb");

		size = strtoul(argv[3], NULL, 0);
		base = strtoul(argv[4], NULL, 0);
		index = strtoul(argv[5], NULL, 0);
		tags = malloc(size + 16);
		if (!file || !tags || fseek(file, (long)strtoul(argv[2], NULL, 0), SEEK_SET) || fread(tags, 1, size, file) != size)
			return 2;
		fclose(file);
	}
	else
	{
		/* every word of the section is 0x1000 (or the byte given, as 0x4000):
		as a block's count, 4096 elements; as its address (the base is 0),
		the bytes at 0x1000; as a data's size, 4096 bytes from there. So each
		block of each element is 4096 more elements with blocks of their
		own, level after level */
		unsigned long at, group = 0;
		unsigned char word = argc == 2 ? (unsigned char)strtoul(argv[1], NULL, 0) : 0x10;
		long g;

		size = 8UL * 1024 * 1024;
		base = 0;
		index = 0x100;
		tags = malloc(size + 16);
		if (!tags)
			return 2;
		for (at = 0; at + 3 < size; at += 4)
		{
			tags[at] = 0; tags[at + 1] = 0; tags[at + 2] = word; tags[at + 3] = 0;
		}
		/* (a group whose structure has a block with blocks under it: the scenario) */
		for (g = 0; g < (long)(sizeof(h3x_groups) / sizeof(h3x_groups[0])); g++)
		{
			if (h3x_groups[g].tag == 'scnr')
				group = h3x_groups[g].tag;
		}
		if (!group)
			return 3;
		/* the index at 0x100: one group at 0x200, one tag at 0x300 */
		memset(tags + 0x100, 0, 0x300);
		tags[0x103] = 1;                    /* groups */
		tags[0x106] = 0x02;                 /* at 0x200 */
		tags[0x10B] = 1;                    /* tags */
		tags[0x10E] = 0x03;                 /* at 0x300 */
		tags[0x200] = (unsigned char)(group >> 24); tags[0x201] = (unsigned char)(group >> 16);
		tags[0x202] = (unsigned char)(group >> 8); tags[0x203] = (unsigned char)group;
		tags[0x306] = 0x10;                 /* the tag's address: 0x1000 */
	}
	translated = h3x_translate(tags, size, base, index, FALSE, &section, why, sizeof(why));
	printf("%s %lu %lu %lu %s\n", translated ? "translated" : "refused", size, translated ? section.size : 0UL,
		largest_request, why);
	return 0;
}
"""


@pytest.fixture(scope="module")
def binary(tmp_path_factory):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    directory = tmp_path_factory.mktemp("h3_x360")
    (directory / "cseries.h").write_text(CSERIES)
    (directory / "h2_heap.h").write_text(HEAP)
    source = directory / "harness.c"
    source.write_text(HARNESS)
    # (the unit's text beside the stand-ins, so that its includes find them
    # before the game's own; its tables and header from where they are)
    (directory / "h3_x360.c").write_text(UNIT.read_text(encoding="utf-8"))
    out = directory / "harness"
    subprocess.run([cc, "-std=gnu99", "-O1", "-w", "-I", str(directory), "-I", str(UNIT.parent),
                    "-o", str(out), str(source)], check=True)
    return out


def test_blocks_that_share_their_bytes_are_translated_once(binary):
    result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=120)
    verdict, size, out, largest, _ = (result.stdout.strip() + " ").split(" ", 4)
    assert result.returncode == 0 and verdict == "translated", result.stdout
    # (one copy of each structure's 4096 elements, whatever the number of
    # references to them: within the budget)
    budget = int(size) * 4 + 16 * 1024 * 1024
    assert int(out) < budget and int(largest) <= budget + budget // 2, (out, largest, budget)


def test_blocks_past_the_budget_are_refused_within_it(binary):
    # (16384 elements each: once each is still more than the budget)
    result = subprocess.run([str(binary), "0x40"], capture_output=True, text=True, timeout=120)
    verdict, size, _, largest, why = result.stdout.strip().split(" ", 4)
    assert result.returncode == 0 and verdict == "refused", result.stdout
    assert why == "its tags come to more than a map's can"
    # (never grown past the budget's size and one step of growing beyond it)
    budget = int(size) * 4 + 16 * 1024 * 1024
    assert int(largest) <= budget + budget // 2, (largest, budget)


def test_the_discs_maps_come_out_smaller_than_their_sections(binary):
    folder = os.environ.get("HALO_H3_X360_MAPS")
    if not folder:
        pytest.skip("HALO_H3_X360_MAPS is not set (a folder of the 360's maps)")
    maps = sorted(Path(folder).glob("*.map"))
    assert maps
    checked = 0
    for path in maps:
        with open(path, "rb") as file:
            header = file.read(0x3000)
        if header[:4] != b"head" or struct.unpack(">I", header[4:8])[0] != 11:
            continue
        mask = struct.unpack(">I", header[0x46C + 8:0x46C + 12])[0]
        address, size = struct.unpack(">II", header[0x47C + 16:0x47C + 24])
        offset = (address + mask) & 0xFFFFFFFF
        # (the shared maps hold resources and no tags)
        if not size:
            continue
        checked += 1
        base, index = struct.unpack(">I", header[0x2E8:0x2EC])[0], struct.unpack(">I", header[0x10:0x14])[0]
        result = subprocess.run([str(binary), str(path), str(offset), str(size), str(base), str(index)],
                                capture_output=True, text=True, timeout=300)
        verdict, _, out, _, _ = (result.stdout.strip() + " ").split(" ", 4)
        assert result.returncode == 0 and verdict == "translated", (path.name, result.stdout)
        # (0.73 to 0.90 times the section on the disc's maps: their shared
        # blocks once each. With a copy for every reference, 1.0 to 1.2 times)
        assert int(out) < int(size), (path.name, size, out)
    assert checked
