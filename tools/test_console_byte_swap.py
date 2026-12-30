"""A big-endian console (HALO_BIG_ENDIAN: the Xbox 360, the Wii U) reads the
Xbox's little-endian maps through port/console/game: cache_byte_swap.c puts a
map's header and tag index in the console's byte order, tag_byte_swap.c its
tags, by the generated layouts of tag_byte_swap_tables.c.

No big-endian machine builds in CI, so this builds those three files for the
build machine with TAG_BYTE_SWAP_EMULATE_BIG_ENDIAN (their words read and
written as the console reads and writes them), gives them a small map's
header and tags made here in the Xbox's byte order, and reads the result as a
big-endian machine would:

- every field of the header, the tag header and the tag index has its value;
- a font's header has its fields (the two packed character code words are
  two shorts, not one long: swapped as a long they trade places), its
  characters' fields theirs, and its pixels, bytes, are left alone;
- a string list's UTF-16 text, tag data the layouts do not describe, is
  swapped a character at a time;
- a grenade HUD's multitexture overlay has its map scales and offsets
  (floats the tables once left in the map's order);
- a chicago shader's swap ends where its 108 bytes do (a model shader's
  structure under its name once carried it 72 bytes into what followed);
- a tag whose group has no layout is left as it is;
- no byte is swapped twice (which puts it back in the map's order);
- a header already in the console's order (its own cached copy) is left."""
import shutil
import struct
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
CONSOLE = ROOT / "port" / "console"

BASE = 0x803A6000  # the Xbox's tag cache address

HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cache_byte_swap.h"
#include "tag_byte_swap.h"

extern unsigned char *tag_byte_swap_test_base;
extern unsigned long tag_byte_swap_test_size;
extern unsigned char *tag_byte_swap_test_counts;

/* (the game's, which the walker calls: neither is under test here) */
void animation_graph_byte_swap_data(void *graph) { (void)graph; }
unsigned long structure_bsp_cluster_data_offset(void) { return 0; }
void error(int priority, const char *format, ...) { (void)priority; (void)format; }

static unsigned char *read_file(const char *path, unsigned long *size)
{
	FILE *file = fopen(path, "rb");
	unsigned char *data;

	if (!file) exit(2);
	fseek(file, 0, SEEK_END);
	*size = (unsigned long)ftell(file);
	fseek(file, 0, SEEK_SET);
	data = malloc(*size ? *size : 1);
	if (fread(data, 1, *size, file) != *size) exit(2);
	fclose(file);
	return data;
}

static void write_file(const char *path, const unsigned char *data, unsigned long size)
{
	FILE *file = fopen(path, "wb");

	if (!file || fwrite(data, 1, size, file) != size) exit(2);
	fclose(file);
}

/* harness header.in tags.in base_address header.out tags.out counts.out */
int main(int argc, char **argv)
{
	unsigned long header_size, size, base_address;
	unsigned char *header, *tags, *counts;

	if (argc != 7) return 2;
	header = read_file(argv[1], &header_size);
	tags = read_file(argv[2], &size);
	base_address = strtoul(argv[3], NULL, 0);
	counts = calloc(size ? size : 1, 1);

	cache_file_header_byte_swap(header);
	/* (a second time: now the console's own, left as it is) */
	cache_file_header_byte_swap(header);

	if (!cache_file_tags_byte_swap(tags, base_address, size)) return 3;
	tag_byte_swap_test_base = tags;
	tag_byte_swap_test_size = size;
	tag_byte_swap_test_counts = counts;
	tag_byte_swap_tags(tags, base_address, size);

	write_file(argv[4], header, header_size);
	write_file(argv[5], tags, size);
	write_file(argv[6], counts, size);
	return 0;
}
"""

CSERIES_H = """
#include <stdlib.h>
#include <string.h>
#define NONE (-1L)
#define csmemset memset
"""

ERRORS_H = """
enum { _error_silent = 0 };
void error(int priority, const char *format, ...);
"""


def fourcc(text):
    return struct.unpack(">I", text.encode("ascii"))[0]


class Image:
    """a tag cache's bytes in the Xbox's byte order, and what a big-endian
    reader must find in them once swapped: (offset, format, value)"""

    def __init__(self):
        self.data = bytearray()
        self.expected = []
        self.untouched = []

    def reserve(self, size):
        offset = len(self.data)
        self.data += bytes(size)
        # (the game's data is 4-aligned)
        self.data += bytes(-len(self.data) % 4)
        return offset

    def put(self, offset, code, value):
        struct.pack_into("<" + code, self.data, offset, value)
        self.expected.append((offset, code, value))

    def raw(self, offset, data):
        self.data[offset:offset + len(data)] = data
        self.untouched.append((offset, bytes(data)))


def make_header():
    header = bytearray(0x800)
    fields = [(0x0, "I", fourcc("head")), (0x4, "I", 5), (0x8, "I", 0x00A1B2C3), (0x10, "I", 0x0089F000),
              (0x14, "I", 0x00123456), (0x60, "H", 1), (0x64, "I", 0xDEADBEEF), (0x7FC, "I", fourcc("foot"))]
    for offset, code, value in fields:
        struct.pack_into("<" + code, header, offset, value)
    names = [(0x20, b"bloodgulch"), (0x40, b"01.10.12.2276")]
    for offset, name in names:
        header[offset:offset + len(name)] = name
    return header, fields, names


def make_tags():
    image = Image()
    header = image.reserve(0x24)
    instances = image.reserve(5 * 0x20)

    # a font: struct font_header (source/text/font_group.h)
    font = image.reserve(156)
    image.put(font + 0x0, "I", 0x11223344)
    for index, value in enumerate((0x0102, 0x0304, 0x0506, 0x0708, 0x8140, 0x9FFC)):
        image.put(font + 0x4 + index * 2, "H", value)
    characters = image.reserve(2 * 20)
    image.put(font + 0x7C, "I", 2)
    image.put(font + 0x80, "I", BASE + characters)
    # (struct font_character: seven shorts, then the pixels' offset)
    for element in range(2):
        for index in range(7):
            image.put(characters + element * 20 + index * 2, "H", 0x1000 * (element + 1) + index)
        image.put(characters + element * 20 + 16, "I", 0x00010000 * (element + 1))
    pixels = image.reserve(16)
    image.put(font + 0x88, "I", 16)
    image.put(font + 0x94, "I", BASE + pixels)
    image.raw(pixels, bytes(range(1, 17)))

    # a string list: a block of tag data, each a UTF-16 string
    strings = image.reserve(12)
    entries = image.reserve(2 * 20)
    image.put(strings + 0x0, "I", 2)
    image.put(strings + 0x4, "I", BASE + entries)
    for index, text in enumerate(("HALO", "Blood Gulchハ")):
        encoded = (text + "\0").encode("utf-16-le")
        at = image.reserve(len(encoded))
        image.put(entries + index * 20 + 0x0, "I", len(encoded))
        image.put(entries + index * 20 + 0xC, "I", BASE + at)
        for character, code in enumerate(struct.unpack(f"<{len(encoded) // 2}H", encoded)):
            image.put(at + character * 2, "H", code)

    # a grenade HUD with one multitexture overlay (source/interface/hud_draw.c)
    grenades = image.reserve(504)
    overlay = image.reserve(480)
    image.put(grenades + 0x7C, "I", 1)
    image.put(grenades + 0x80, "I", BASE + overlay)
    image.put(overlay + 0x0, "H", 0x0003)
    image.put(overlay + 0x2, "H", 2)
    for index in range(12):
        image.put(overlay + 0x34 + index * 4, "f", 0.25 * (index + 1))
    image.put(overlay + 0x64, "I", fourcc("bitm"))
    image.put(overlay + 0x70, "I", 0xE1740005)

    # a chicago shader, 108 bytes (struct shader_transparent_chicago_definition,
    # source/shaders/shaders.c): what lies after it is not its own
    chicago = image.reserve(108)
    image.put(chicago + 0x24, "H", 6)
    image.put(chicago + 0x60, "H", 0x0004)
    after = image.reserve(72)
    image.raw(after, bytes(range(0x80, 0x80 + 72)))

    # a tag of a group the tables do not have: left as it is
    other = image.reserve(16)
    image.raw(other, bytes(range(0x40, 0x50)))

    tags = [("font", font), ("ustr", strings), ("grhi", grenades), ("schi", chicago), ("zzzz", other)]
    for index, (group, at) in enumerate(tags):
        instance = instances + index * 0x20
        image.put(instance + 0x0, "I", fourcc(group))
        image.put(instance + 0x4, "I", 0xFFFFFFFF)
        image.put(instance + 0x8, "I", 0xFFFFFFFF)
        image.put(instance + 0xC, "I", 0xE1740000 + index)
        image.put(instance + 0x10, "I", 0)
        image.put(instance + 0x14, "I", BASE + at)
    image.put(header + 0x0, "I", BASE + instances)
    image.put(header + 0x4, "I", 0xE1740000)
    image.put(header + 0x8, "I", 0x0BADF00D)
    image.put(header + 0xC, "I", len(tags))
    for offset in (0x10, 0x14, 0x18, 0x1C):
        image.put(header + offset, "I", 0)
    image.put(header + 0x20, "I", fourcc("tags"))
    return image


@pytest.fixture(scope="module")
def swapped(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    folder = tmp_path_factory.mktemp("console_byte_swap")
    (folder / "harness.c").write_text(HARNESS)
    (folder / "cseries.h").write_text(CSERIES_H)
    (folder / "errors.h").write_text(ERRORS_H)
    binary = folder / "harness"
    subprocess.run(
        [compiler, "-O1", "-Wall", "-Werror", "-DTAG_BYTE_SWAP_EMULATE_BIG_ENDIAN", f"-I{folder}",
         f"-I{CONSOLE / 'include'}", str(folder / "harness.c"), str(CONSOLE / "game" / "cache_byte_swap.c"),
         str(CONSOLE / "game" / "tag_byte_swap.c"), str(CONSOLE / "game" / "tag_byte_swap_tables.c"),
         "-o", str(binary)],
        check=True)
    header, header_fields, header_names = make_header()
    image = make_tags()
    (folder / "header.in").write_bytes(header)
    (folder / "tags.in").write_bytes(image.data)
    subprocess.run(
        [str(binary), str(folder / "header.in"), str(folder / "tags.in"), hex(BASE), str(folder / "header.out"),
         str(folder / "tags.out"), str(folder / "counts.out")],
        check=True)
    return {
        "header": (folder / "header.out").read_bytes(), "header_fields": header_fields,
        "header_names": header_names, "image": image, "tags": (folder / "tags.out").read_bytes(),
        "counts": (folder / "counts.out").read_bytes(),
    }


def test_cache_header_fields(swapped):
    for offset, code, value in swapped["header_fields"]:
        assert struct.unpack_from(">" + code, swapped["header"], offset)[0] == value, hex(offset)
    for offset, name in swapped["header_names"]:
        assert swapped["header"][offset:offset + len(name)] == name


def test_tag_fields_read_big_endian(swapped):
    image = swapped["image"]
    wrong = [
        (hex(offset), code, value, struct.unpack_from(">" + code, swapped["tags"], offset)[0])
        for offset, code, value in image.expected
        if struct.unpack_from(">" + code, swapped["tags"], offset)[0] != value]
    assert not wrong


def test_bytes_left_alone(swapped):
    for offset, data in swapped["image"].untouched:
        assert swapped["tags"][offset:offset + len(data)] == data, hex(offset)


def test_nothing_swapped_twice(swapped):
    assert max(swapped["counts"]) <= 1
    assert len(swapped["tags"]) == len(swapped["image"].data)
