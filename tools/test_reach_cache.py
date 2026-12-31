"""Reach's maps through Halo 3's cache reader (port/linux/game/reach,
port/linux/game/halo2/h3_cache.c, port/linux/game/content_map_header.h):
configure.py --reach (HALO_REACH), then HALO_REACH=1.

Synthetic bytes only: no map is read, fetched or written but the made-up
ones here. A made-up map is shaped as Reach's are (reach/reach_cache.h):
a 0xA000 byte header with 'foot' at 0x9FFC and nothing at Halo 3's 0x3FFC,
its tag pointers the address over four less 0x50000000, and 17 string id
sets. Checked:
- the header's kind (content_map_header.h): Halo 3's with HALO_REACH=1 in the
  Reach build, none without it or in any other build; a Halo 3 header stays
  Halo 3's either way;
- the cache reader opens the made-up Reach map only in the Reach build with
  HALO_REACH=1 (and not without its 'foot' at 0x9FFC), says it is Reach's, and reads a page through its biased
  pointers (zone, play, page) to the bytes put there;
- the same map with Halo 3's pointers and 'foot' still opens as Halo 3's,
  and is not Reach's;
- the geometry reader (reach/reach_geometry.c) finds no level in it and says
  so, and refuses a Halo 3 map."""
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
GAME = ROOT / "port/linux/game"
HALO2 = GAME / "halo2"
HALO3 = GAME / "halo3"
REACH = GAME / "reach"
NATIVE = ROOT / "port/common/native/game"
ZLIB = ROOT / "port/third_party/zlib"
# (Halo 2 mode's folder's files the units include)
REWRITTEN = {"h3_cache.c", "h3_cache.h", "h3_x360.c", "h3_x360.h", "h3_x360_tags.inc", "h3_x360_odst_tags.inc",
             "h2_heap.h", "h2_build_heap.h", "h3_map_variant.h", "h2_workshop_maps.h"}
UNITS = [HALO2 / "h3_cache.c", HALO2 / "h3_x360.c", HALO3 / "h3_tags.c", NATIVE / "native_tags.c",
         REACH / "reach_geometry.c"]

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
#include "reach_geometry.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...)
{
	(void)format;
}

void h3_map_variant_cache_opened(struct h3_cache *cache, char const *maps_directory)
{
	(void)cache;
	(void)maps_directory;
}

char const *h3_workshop_shared_folder(char const *map_folder, char const *file)
{
	(void)file;
	return map_folder;
}

/* "open dir name": what the reader makes of it, and its page's first bytes */
int main(int argc, char **argv)
{
	char why[256] = "";
	struct h3_cache *cache;
	unsigned char out[0x40];
	struct reach_geometry_stats stats;
	int k;

	if (argc != 4 || strcmp(argv[1], "open"))
		return 2;
	cache = h3_cache_open(argv[2], argv[3], why, sizeof(why));
	if (!cache)
	{
		printf("refused %s\n", why);
		return 0;
	}
	printf("opened reach %d tags %ld\n", (int)h3_cache_is_reach(cache), h3_cache_tag_count(cache));
	if (h3_cache_page_range_read(cache, 0, 0x10, sizeof(out), out))
	{
		printf("page ");
		for (k = 0; k < (int)sizeof(out); k++)
			printf("%02x", out[k]);
		printf("\n");
	}
	else
		printf("unread\n");
	why[0] = 0;
	printf("geometry %d %s\n", (int)reach_level_geometry(cache, NULL, NULL, &stats, why, sizeof(why)), why);
	h3_cache_close(cache);
	return 0;
}
"""

KIND = r"""
#include "content_map_header.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
	static unsigned char header[0xA000];
	FILE *f = argc == 2 ? fopen(argv[1], "rb") : NULL;
	size_t got;

	if (!f)
		return 2;
	got = fread(header, 1, sizeof(header), f);
	fclose(f);
	/* (the whole header, as a reader of 0xA000 bytes has it, and Halo 3's 0x4000 alone) */
	printf("kind %d halo3 %d short %d\n", content_map_kind_of_little_endian(header, got, 13),
		content_map_kind_of_little_endian(header, got, 13) == CONTENT_MAP_KIND_HALO3_MCC,
		content_map_kind_of_little_endian(header, 0x4000, 13) == CONTENT_MAP_KIND_HALO3_MCC);
	return 0;
}
"""

PAYLOAD = bytes((7 * i + 3) & 0xFF for i in range(0x80))
REACH_BIAS = 0x50000000


def compiler():
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    return cc


def build_reader(directory: Path, reach: bool) -> Path:
    """the reader as the 64-bit builds compile it (tools/lp64_rewrite.py: long
    keeps its 32 bits), with HALO_REACH or without"""
    cc = compiler()
    copy = directory / "lp64"
    for folder_path in (HALO2, HALO3, NATIVE, REACH):
        for path in sorted(folder_path.iterdir()):
            if path.suffix in (".c", ".h", ".inc") and (path.name in REWRITTEN or folder_path != HALO2):
                out = copy / path.relative_to(ROOT)
                out.parent.mkdir(parents=True, exist_ok=True)
                subprocess.run([sys.executable, str(ROOT / "tools/lp64_rewrite.py"), "--output", str(out), str(path)],
                               check=True)
    (copy / "port/third_party").symlink_to(ROOT / "port/third_party", target_is_directory=True)
    (directory / "cseries.h").write_text(CSERIES)
    subprocess.run([sys.executable, str(ROOT / "tools/lp64_rewrite.py"), "--output", str(directory / "harness.c"),
                    "/dev/stdin"], input=HARNESS, text=True, check=True)
    units = [copy / unit.relative_to(ROOT) for unit in UNITS]
    out = directory / "reader"
    subprocess.run([cc, "-std=gnu11", "-O1", "-w", "-DZ_PREFIX", *(["-DHALO_REACH"] if reach else []),
                    "-I", str(directory), "-I", str(copy / HALO2.relative_to(ROOT)),
                    "-I", str(copy / HALO3.relative_to(ROOT)), "-I", str(copy / REACH.relative_to(ROOT)),
                    "-I", str(ZLIB), "-o", str(out), str(directory / "harness.c"), *(str(unit) for unit in units),
                    *(str(path) for path in sorted(ZLIB.glob("*.c"))), "-lpthread"], check=True)
    return out


@pytest.fixture(scope="module")
def reader(tmp_path_factory):
    return build_reader(tmp_path_factory.mktemp("reach_reader"), True)


@pytest.fixture(scope="module")
def plain_reader(tmp_path_factory):
    """the reader as every other build has it: no HALO_REACH"""
    return build_reader(tmp_path_factory.mktemp("plain_reader"), False)


def build_kind(directory: Path, reach: bool) -> Path:
    source = directory / "kind.c"
    source.write_text(KIND)
    out = directory / "kind"
    subprocess.run([compiler(), "-std=c99", "-w", *(["-DHALO_REACH"] if reach else []), "-I", str(GAME),
                    "-o", str(out), str(source)], check=True)
    return out


def made_map(path: Path, reach: bool, string_sets: int, reach_foot: bool = True):
    """a made-up MCC map, two tags (zone and play) and one page of PAYLOAD,
    shaped as Reach's (reach: no 'foot', pointers less REACH_BIAS) or as Halo
    3's (as tools/test_h3_native_tags.py's layout_map)"""
    packer = zlib.compressobj(9, zlib.DEFLATED, -15)
    packed = packer.compress(PAYLOAD) + packer.flush()
    # (Reach's sections after its 0xA000 byte header, Halo 3's after its 0x4000)
    first = 0xA000 if reach else 0x4000
    debug_at, resource_at, tags_at, tags_size = first, first + 0x1000, first + 0x2000, 0x1000
    base = 0x50010000
    page_at = 0x100
    data = bytearray(tags_at + tags_size)

    def put(at, fmt, *values):
        struct.pack_into("<" + fmt, data, at, *values)

    def pointer(address):
        return (base + address - (REACH_BIAS if reach else 0)) >> 2

    def block(at, count, address):
        put(tags_at + at, "II", count, pointer(address) if count else 0)

    put(0, "4sI", b"daeh", 13)
    if not reach:
        put(0x3FFC, "4s", b"toof")
    elif reach_foot:
        put(0x9FFC, "4s", b"toof")
    put(0x18, "h", 1)
    data[0xC0:0xC4] = b"made"
    put(0x20, "IIII", 0, debug_at, 0, debug_at)
    put(0x30, "IIII", 0, debug_at, 0, debug_at)
    put(0x40, "II", string_sets, debug_at)
    put(0x2E0, "QQ", base, base)
    put(0x4DC, "IIIIII", debug_at, 0x100, resource_at, 0x1000, tags_at, tags_size)
    put(tags_at, "IIQIIQ", 2, 0, base + 0x40, 2, 0, base + 0x80)
    put(tags_at + 0x40, "4s", b"enoz")
    put(tags_at + 0x50, "4s", b"yalp")
    put(tags_at + 0x80, "hHI", 0, 0xE000, pointer(0x200))
    put(tags_at + 0x88, "hHI", 1, 0xE001, pointer(0x500))
    block(0x500 + 0x18, 1, 0x600)
    block(0x500 + 0x3C, 1, 0x700)
    block(0x200 + 0x64, 1, 0x800)
    put(tags_at + 0x200 + 0x148, "I", 0x10)
    put(tags_at + 0x200 + 0x154, "I", pointer(0x900))
    put(tags_at + 0x600 + 4, "hHIII", -1, 0, page_at, len(packed), len(PAYLOAD))
    put(tags_at + 0x700, "hhII", 0, -1, 0, 0)
    data[resource_at + page_at:resource_at + page_at + len(packed)] = packed
    path.write_bytes(bytes(data))


def run(binary, *args, reach_on: bool):
    env = {"PATH": "/usr/bin:/bin"}
    if reach_on:
        env["HALO_REACH"] = "1"
    result = subprocess.run([str(binary), *args], capture_output=True, text=True, timeout=120, env=env)
    assert result.returncode == 0, result.stdout + result.stderr
    return result.stdout


def test_reach_map_opens_with_the_build_and_the_switch(reader, tmp_path):
    made_map(tmp_path / "made.map", reach=True, string_sets=17)
    text = run(reader, "open", str(tmp_path) + "/", "made", reach_on=True)
    assert "opened reach 1 tags 2" in text, text
    assert f"page {PAYLOAD[0x10:0x50].hex()}" in text, text
    assert "geometry 0 it has no structure BSP with a lightmap BSP" in text, text


def test_reach_map_refused_without_the_switch(reader, tmp_path):
    made_map(tmp_path / "made.map", reach=True, string_sets=17)
    assert "refused" in run(reader, "open", str(tmp_path) + "/", "made", reach_on=False)


def test_reach_map_refused_without_its_foot(reader, tmp_path):
    made_map(tmp_path / "made.map", reach=True, string_sets=17, reach_foot=False)
    assert "refused" in run(reader, "open", str(tmp_path) + "/", "made", reach_on=True)


def test_reach_map_refused_in_other_builds(plain_reader, tmp_path):
    made_map(tmp_path / "made.map", reach=True, string_sets=17)
    assert "refused" in run(plain_reader, "open", str(tmp_path) + "/", "made", reach_on=True)


@pytest.mark.parametrize("reach_on", [False, True])
def test_halo3_map_stays_halo3s(reader, plain_reader, tmp_path, reach_on):
    made_map(tmp_path / "made.map", reach=False, string_sets=1)
    for binary in (reader, plain_reader):
        text = run(binary, "open", str(tmp_path) + "/", "made", reach_on=reach_on)
        assert "opened reach 0 tags 2" in text, text
        assert f"page {PAYLOAD[0x10:0x50].hex()}" in text, text
    assert "geometry 0 it is not a Reach map" in run(reader, "open", str(tmp_path) + "/", "made", reach_on=reach_on)


def test_halo3_keeps_its_string_set_limit(reader, tmp_path):
    """17 sets are Reach's: a Halo 3 map with them is still damaged"""
    made_map(tmp_path / "made.map", reach=False, string_sets=17)
    assert "refused its string ids are damaged" in run(reader, "open", str(tmp_path) + "/", "made", reach_on=True)


@pytest.mark.parametrize("reach_build,reach_on,reach_map,halo3", [
    (True, True, True, 1),
    (True, True, "no foot", 0),
    (True, False, True, 0),
    (False, True, True, 0),
    (True, True, False, 1),
    (False, False, False, 1),
])
def test_header_kind(tmp_path, reach_build, reach_on, reach_map, halo3):
    made_map(tmp_path / "made.map", reach=bool(reach_map), string_sets=17 if reach_map else 1,
             reach_foot=reach_map is True)
    kind = build_kind(tmp_path, reach_build)
    assert f"halo3 {halo3}" in run(kind, str(tmp_path / "made.map"), reach_on=reach_on)
