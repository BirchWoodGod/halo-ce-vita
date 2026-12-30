"""The big-endian consoles swap a map's tags as they load
(port/console/game/tag_byte_swap.c): each element's fields, then each of
its blocks' elements, to 16 blocks deep. A block that points back at an
element above it was followed again at every depth, each time once for
each of its elements: a map with one such block never finished loading.

An element whose fields were all swapped before is now not followed again
(its blocks were followed the first time), which also covers the elements
a Halo CE+ map shares between blocks. With no memory for the marks, the
walk ends once it has reached as many elements as the region has bytes.

The walker (through swap_element) is taken from the source and run, as the
console reads words, over tags made here."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SWAP = (ROOT / "port/console/game/tag_byte_swap.c").read_text(encoding="utf-8")
HEADER = (ROOT / "port/console/include/tag_byte_swap.h").read_text(encoding="utf-8")

HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define TAG_BYTE_SWAP_EMULATE_BIG_ENDIAN
#define _error_silent 0
static void error(int kind, char const *format, ...) { (void)kind; (void)format; }
@STRUCTS@
/* layout 0: an element of 16 bytes: four words (a value, a block's count and
address, a value), the block's elements of layout 0 again.
layout 1: 16 bytes: the same, its block's elements of layout 2.
layout 2: 8 bytes: two words */
const struct tag_swap_op tag_swap_ops[] =
{
	{ 0, 4, 4 }, { 4, 0, 0 },
	{ 0, 4, 4 }, { 4, 0, 2 },
	{ 0, 4, 2 },
};
const struct tag_swap_layout tag_swap_layouts[] = { { 16, 0, 2 }, { 16, 2, 2 }, { 8, 4, 1 } };
@WALKER@
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
#define ADDRESS 0x80000000UL
enum { BYTES = 4096 };
static unsigned char tags[BYTES], counts[BYTES];
static unsigned long marks[BYTES / 32];

/* a word as the map has it (little-endian) */
static void put(unsigned long offset, unsigned long value)
{
	tags[offset] = (unsigned char)value;
	tags[offset + 1] = (unsigned char)(value >> 8);
	tags[offset + 2] = (unsigned char)(value >> 16);
	tags[offset + 3] = (unsigned char)(value >> 24);
}

static void element(unsigned long offset, unsigned long count, unsigned long block_offset)
{
	put(offset, 0x11223344UL);
	put(offset + 4, count);
	put(offset + 8, count ? ADDRESS + block_offset : 0);
	put(offset + 12, 0x55667788UL);
}

static void begin(struct swap_region *region, int with_marks)
{
	memset(tags, 0, sizeof(tags));
	memset(counts, 0, sizeof(counts));
	memset(marks, 0, sizeof(marks));
	memset(region, 0, sizeof(*region));
	region->base = tags;
	region->address = ADDRESS;
	region->size = BYTES;
	tag_byte_swap_test_base = tags;
	tag_byte_swap_test_size = BYTES;
	tag_byte_swap_test_counts = counts;
	swap_done_base = tags;
	swap_done_size = BYTES;
	swap_done = with_marks ? marks : NULL;
}

/* every byte of [offset, offset + size) swapped times times */
static int swapped(unsigned long offset, unsigned long size, int times)
{
	unsigned long index;

	for (index = 0; index < size; index++)
	{
		if (counts[offset + index] != times)
			return 0;
	}
	return 1;
}

int main(int argc, char **argv)
{
	struct swap_region region;
	int with_marks = argc > 1 && !strcmp(argv[1], "marks");
	unsigned long index;

	/* eight elements, each one's block all eight again */
	begin(&region, with_marks);
	for (index = 0; index < 8; index++)
		element(index * 16, 8, 0);
	swap_element(&region, 0, ADDRESS, 0);
	if (with_marks)
	{
		/* (each swapped once, each followed once) */
		CHECK(swapped(0, 8 * 16, 1));
		CHECK(swapped(8 * 16, BYTES - 8 * 16, 0));
		CHECK(region.elements == 1 + 8 + 7 * 8);
		CHECK(region.revisits == 1 + 7 * 8);
		CHECK(read32(tags) == 0x11223344UL && read32(tags + 4) == 8 && read32(tags + 8) == ADDRESS);
		CHECK(region.bad_blocks == 0);
	}
	else
	{
		/* (nothing says an element was reached before: it ends all the same) */
		CHECK(region.elements == BYTES);
		CHECK(region.revisits > 0);
	}

	/* an element whose block is itself */
	begin(&region, with_marks);
	element(0, 1, 0);
	swap_element(&region, 0, ADDRESS, 0);
	CHECK(region.elements <= 17);
	if (with_marks)
		CHECK(swapped(0, 16, 1) && region.elements == 2 && region.revisits == 1);

	/* two elements that share one block of three, each of those with two
	of its own: shared, not a loop. All of it swapped once, with the marks */
	begin(&region, with_marks);
	element(0, 3, 64);
	element(16, 3, 64);
	for (index = 0; index < 3; index++)
	{
		element(64 + index * 16, 2, 256 + index * 32);
		element(256 + index * 32, 0, 0);
		element(256 + index * 32 + 16, 0, 0);
	}
	swap_element(&region, 0, ADDRESS, 0);
	/* (the second parent's own fields; then its block, reached before) */
	swap_element(&region, 0, ADDRESS + 16, 0);
	if (with_marks)
	{
		CHECK(swapped(0, 32, 1));
		CHECK(swapped(64, 48, 1));
		CHECK(swapped(256, 96, 1));
		CHECK(region.revisits == 3 && region.bad_blocks == 0);
		CHECK(region.elements == 1 + 3 + 6 + 1 + 3);
	}

	/* layout 1 over layout 2: a tag as most are, nothing shared */
	begin(&region, with_marks);
	element(0, 4, 512);
	for (index = 0; index < 8; index++)
		put(512 + index * 4, index);
	swap_element(&region, 1, ADDRESS, 0);
	CHECK(swapped(0, 16, 1) && swapped(512, 32, 1) && swapped(544, 64, 0));
	CHECK(region.elements == 5 && region.blocks == 1 && region.revisits == 0 && region.bad_blocks == 0);
	for (index = 0; index < 8; index++)
		CHECK(read32(tags + 512 + index * 4) == index);
	printf("ok\n");
	return 0;
}
"""


@pytest.fixture(scope="module")
def binary(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    directory = tmp_path_factory.mktemp("tag_swap_revisits")
    structs = HEADER[HEADER.index("struct tag_swap_op\n"):HEADER.index("extern const struct tag_swap_op")]
    walker = SWAP[SWAP.index("#define MAXIMUM_DEPTH"):SWAP.index("static long group_layout(")]
    source = directory / "tag_swap_revisits.c"
    source.write_text(HARNESS.replace("@STRUCTS@", structs).replace("@WALKER@", walker))
    out = directory / "tag_swap_revisits"
    subprocess.run([compiler, "-std=c99", "-O1", "-Wall", "-Werror", "-Wno-unused-function", "-Wno-unused-variable",
                    "-o", str(out), str(source)], check=True, capture_output=True, text=True)
    return out


@pytest.mark.parametrize("marks", ["marks", "none"])
def test_a_block_that_points_back_ends(binary, marks):
    # (as it was, the first case alone is 8^16 elements: it never came back)
    result = subprocess.run([str(binary), marks], capture_output=True, text=True, timeout=60)
    assert result.returncode == 0 and result.stdout == "ok\n", result.stdout + result.stderr


def test_the_swapped_bytes_are_as_before():
    # (what a swap writes is unchanged, so a console's kept copy of a map's
    # swapped tags stays good)
    assert "#define TAG_BYTE_SWAP_CODE_VERSION 2" in HEADER


def test_the_generator_reads_every_tag_schema():
    # (the Shadowrun and OpenSauce schemas live beside their modes, not in the
    # content module's folder: their tags get swap tables too)
    import importlib.util
    spec = importlib.util.spec_from_file_location("tag_swap_generate", ROOT / "tools/tag_swap_generate.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    names = [path.relative_to(ROOT).as_posix() for path in module.schema_files()]
    assert names == sorted(set(names))
    assert "port/common/modes/shadowrun/game/tag_schema_shadowrun.c" in names
    assert "port/common/modes/opensauce/game/tag_schema_opensauce.c" in names
    assert "port/common/content/game/tag_schema_groups.c" in names
    assert module.is_schema_unit("port/common/modes/opensauce/game/tag_schema_opensauce.c")
