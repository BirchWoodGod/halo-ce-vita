"""Halo 2 kit reader: a bitmap's levels as Halo PC lays them out
(port/linux/game/halo2/scene_pack_ce.c, pc_level_offset) take as many bytes
as the levels it then reads and copies (level_bytes). A compressed bitmap
under 4 texels a side is still a whole block at every level: a 2x2 DXT1 is
8 bytes, not 2, so a buffer sized by the layout never comes up short of
what is copied out of it."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
READER = ROOT / "port" / "linux" / "game" / "halo2" / "scene_pack_ce.c"


def compiler():
	for name in ("cc", "clang", "gcc"):
		if shutil.which(name):
			return name
	pytest.skip("needs a C compiler")


def piece(text, start, end):
	at = text.index(start)
	return text[at:text.index(end, at)]


HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#define MAX(a, b) ((a) > (b) ? (a) : (b))
enum
{
	BITMAP_TYPE_2D = 0, BITMAP_TYPE_3D = 1, BITMAP_TYPE_CUBE_MAP = 2,
	NUMBER_OF_BITMAP_FORMATS = 18, BITMAP_FLAG_COMPRESSED = 1 << 1,
};
struct bitmap_data { short type, format, flags, width, height, depth, mipmap_count; };
%s
int main(int argc, char **argv)
{
	struct bitmap_data bitmap = { 0 };
	unsigned long levels = 0;
	short level;

	bitmap.type = (short)atoi(argv[1]);
	bitmap.format = (short)atoi(argv[2]);
	bitmap.flags = (short)atoi(argv[3]);
	bitmap.width = (short)atoi(argv[4]);
	bitmap.height = (short)atoi(argv[5]);
	bitmap.depth = 1;
	bitmap.mipmap_count = (short)atoi(argv[6]);
	for (level = 0; level <= bitmap.mipmap_count; level++)
		levels += level_bytes(&bitmap, level);
	printf("%%lu %%lu\n", pc_level_offset(&bitmap, (short)(bitmap.mipmap_count + 1)), levels);
	return 0;
}
"""


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	text = READER.read_text()
	functions = piece(text, "/* bits a pixel, by format", "/* the Xbox's levels of it")
	folder = tmp_path_factory.mktemp("kit_bitmap_layout")
	(folder / "layout.c").write_text(HARNESS % functions)
	subprocess.run([compiler(), "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", str(folder / "layout.c"), "-o",
		str(folder / "layout")], check=True)
	return folder / "layout"


def layout(program, *values):
	out = subprocess.run([str(program)] + [str(v) for v in values], capture_output=True, text=True, check=True)
	pc, levels = out.stdout.split()
	return int(pc), int(levels)


DXT1, DXT5, A8R8G8B8 = 14, 16, 11
COMPRESSED = 2


def test_a_2x2_dxt1_is_one_whole_block(program):
	assert layout(program, 0, DXT1, COMPRESSED, 2, 2, 0) == (8, 8)


@pytest.mark.parametrize("format", [DXT1, 15, DXT5])
@pytest.mark.parametrize("side", [1, 2, 4, 8, 64])
def test_compressed_layout_holds_every_level(program, format, side):
	for other in (1, 2, 4, 16):
		chain = max(side, other).bit_length() - 1
		for mipmaps in range(chain + 1):
			pc, levels = layout(program, 0, format, COMPRESSED, side, other, mipmaps)
			assert pc == levels, (side, other, mipmaps)


def test_compressed_cube_map_small_faces(program):
	pc, levels = layout(program, 2, DXT1, COMPRESSED, 2, 2, 1)
	assert pc == levels == 6 * 8 * 2


def test_uncompressed_layout_unchanged(program):
	# (1 texel a side at the least, no blocks: 4x4, 2x2 and 1x1 of 4 bytes)
	assert layout(program, 0, A8R8G8B8, 0, 4, 4, 2) == ((16 + 4 + 1) * 4, (16 + 4 + 1) * 4)


def test_the_reader_reads_the_layouts_bytes():
	text = READER.read_text()
	assert re.search(r"pc_bytes = .*pc_bytes_of\(&bitmap\)", text)
	assert "MAX(minimum, bitmap->width)" in text
