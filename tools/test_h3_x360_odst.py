"""Halo 3: ODST's Xbox 360 maps (build 13895) are read by the 360 map reader
(port/linux/game/halo2/h3_x360.c) with ODST's own tables
(h3_x360_odst_tags.inc, from Assembly's ODST and ODSTMCC plugins) into MCC
ODST's layout, the one h3_level.c reads ODST's levels in. Halo 3's discs and
the Mythic map pack's (build 12065, Halo 3's layout) keep Halo 3's tables.

h3_x360.c is compiled as it is, with small stand-ins for the game's headers,
and asked:
- which headers are ODST's, by their build;
- where ODST's string ids are in the string table (its own sets);
- to translate a small ODST tag section: a scenario whose script
  expressions block is at ODST's 360 offset, and must come out at MCC
  ODST's, with its constants made little-endian (an object constant by
  ODST's object types, two higher than Halo 3's).

With HALO_ODST_X360_MAPS set to a folder of ODST's 360 maps, each map's own
tag section must translate too (skipped without it)."""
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

HARNESS = r"""
#include "h3_x360.c"
#include <stdio.h>

static void put32(unsigned char *p, unsigned long v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void put16(unsigned char *p, unsigned v) { p[0] = v >> 8; p[1] = v; }
static unsigned long get32le(unsigned char const *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned long)p[3] << 24); }

int main(int argc, char **argv)
{
	if (argc == 3 && !strcmp(argv[1], "build"))
	{
		unsigned char header[0x3000];

		memset(header, 0, sizeof(header));
		memcpy(header + H3X_BUILD_OFFSET, argv[2], strlen(argv[2]));
		printf("%d\n", h3x_header_is_odst(header, sizeof(header)));
		return 0;
	}
	if (argc == 4 && !strcmp(argv[1], "string"))
	{
		printf("%ld\n", h3x_string_index(atoi(argv[2]), strtoul(argv[3], NULL, 0)));
		return 0;
	}
	if (argc == 7 && !strcmp(argv[1], "file"))
	{
		/* (a map's own section: path, offset, size, virtual base, index address) */
		struct h3x_section section;
		char why[128] = "";
		FILE *file = fopen(argv[2], "rb");
		unsigned long size = strtoul(argv[4], NULL, 0);
		unsigned char *tags = malloc(size + 16);

		if (!file || !tags || fseek(file, (long)strtoul(argv[3], NULL, 0), SEEK_SET) || fread(tags, 1, size, file) != size)
			return 2;
		fclose(file);
		if (!h3x_translate(tags, size, strtoul(argv[5], NULL, 0), strtoul(argv[6], NULL, 0), TRUE, &section, why, sizeof(why)))
		{
			printf("refused %s\n", why);
			return 0;
		}
		printf("translated %lu %ld %ld\n", section.size, section.tag_count, section.untranslated);
		return 0;
	}
	{
		/* an ODST section: the index at 0x100, its one group (scnr) at 0x200, its one tag at 0x300 whose scenario is
		at 0x1000, the scenario's script expressions block at ODST's 360 offset (0x4F0): two expressions at 0x3000 */
		unsigned long size = 0x4000, out, block, at;
		unsigned char *tags = calloc(1, size + 16);
		struct h3x_section section;
		char why[128] = "";
		boolean odst = argc > 1 && !strcmp(argv[1], "odst");

		put32(tags + 0x100, 1);
		put32(tags + 0x104, 0x200);
		put32(tags + 0x108, 1);
		put32(tags + 0x10C, 0x300);
		put32(tags + 0x200, 'scnr');
		put32(tags + 0x304, 0x1000);
		put32(tags + 0x1000 + 0x4F0, 2);
		put32(tags + 0x1000 + 0x4F4, 0x3000);
		/* (a short constant, 0x1234: type 7, a constant's flags 9) */
		put16(tags + 0x3000, 0xE373);
		put16(tags + 0x3004, 7);
		put16(tags + 0x3006, 9);
		put32(tags + 0x3008, 0xFFFFFFFFUL);
		tags[0x3010] = 0x12; tags[0x3011] = 0x34;
		/* (an object constant, ODST's type 0x43: the object name's index 5, then 0xFFFF) */
		put16(tags + 0x3018, 0xE374);
		put16(tags + 0x301C, 0x43);
		put16(tags + 0x301E, 9);
		put32(tags + 0x3020, 0xFFFFFFFFUL);
		tags[0x3028] = 0x00; tags[0x3029] = 0x05; tags[0x302A] = 0xFF; tags[0x302B] = 0xFF;
		if (!h3x_translate(tags, size, 0, 0x100, odst, &section, why, sizeof(why)))
		{
			printf("refused %s\n", why);
			return 0;
		}
		out = section.tag_addresses[0];
		block = out + (odst ? H3XO_SCNR_EXPRESSIONS : 0x49C);
		at = get32le(section.data + block + 4) << 2;
		printf("count %lu", get32le(section.data + block));
		if (get32le(section.data + block) == 2)
		{
			unsigned char const *e = section.data + at;

			printf(" salt %04x type %02x%02x flags %02x short %02x%02x object %02x%02x%02x%02x",
				e[0] | (e[1] << 8), e[5], e[4], e[6], e[0x11], e[0x10], e[0x18 + 0x10], e[0x18 + 0x11], e[0x18 + 0x12],
				e[0x18 + 0x13]);
		}
		printf("\n");
		return 0;
	}
}
"""


@pytest.fixture(scope="module")
def binary(tmp_path_factory):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    directory = tmp_path_factory.mktemp("h3_x360_odst")
    (directory / "cseries.h").write_text(CSERIES)
    (directory / "h2_heap.h").write_text("")
    source = directory / "harness.c"
    source.write_text(HARNESS)
    (directory / "h3_x360.c").write_text(UNIT.read_text(encoding="utf-8"))
    out = directory / "harness"
    subprocess.run([cc, "-std=gnu99", "-O1", "-w", "-I", str(directory), "-I", str(UNIT.parent),
                    "-o", str(out), str(source)], check=True)
    return out


def run(binary, *arguments):
    result = subprocess.run([str(binary), *arguments], capture_output=True, text=True, timeout=120)
    assert result.returncode == 0, result.stdout + result.stderr
    return result.stdout.strip()


@pytest.mark.parametrize("build, odst", [
    ("13895.09.04.27.2201.atlas_relea", "1"),
    ("11855.07.08.20.2317.halo3_ship", "0"),
    # (the Mythic map pack's disc: Halo 3's layout)
    ("12065.08.08.26.0819.halo3_ship", "0"),
    ("11856.07.08.20.2332.release", "0"),
    ("", "0"),
])
def test_odst_maps_are_known_by_their_build(binary, build, odst):
    assert run(binary, "build", build) == odst


@pytest.mark.parametrize("odst, string_id, index", [
    # (Assembly's ODST_StringIDs.xml: set 0 below 0x519 as it is, from it after the other sets at 0xD4B)
    (1, 0x00000010, 0x10),
    (1, 0x00000519, 0xD4B),
    (1, 0x00010005, 0x51E),
    (1, 0x00020000, 0xBA3),
    (1, 0x00080001, 0xD3F),
    (1, 0x00090000, -1),
    # (Halo 3's, H3_StringIDs.xml, as before)
    (0, 0x00000010, 0x10),
    (0, 0x000004B7, 0xC11),
    (0, 0x00010005, 0x4BC),
    (0, 0x00080001, 0xC05),
])
def test_odst_string_ids_by_odst_sets(binary, odst, string_id, index):
    assert int(run(binary, "string", str(odst), hex(string_id))) == index


def test_an_odst_scenario_comes_out_in_mcc_odsts_layout(binary):
    # (the block at MCC ODST's offset, 0x4DC; the short and the object constant little-endian, the object's
    # trailing 0xFFFF kept)
    assert run(binary, "odst") == "count 2 salt e373 type 0007 flags 09 short 1234 object 0500ffff"


def test_odst_tables_are_the_generators(tmp_path):
    plugins = os.environ.get("ASSEMBLY_PLUGINS")
    if not plugins:
        pytest.skip("ASSEMBLY_PLUGINS is not set (Assembly's src/Assembly/Plugins at fd14ef3)")
    out = tmp_path / "odst.inc"
    subprocess.run(["python3", str(ROOT / "tools/h3_x360_tables.py"), plugins, str(out), "--odst"], check=True,
                   env=dict(os.environ, ASSEMBLY_COMMIT="fd14ef3"))
    assert out.read_bytes() == (ROOT / "port/linux/game/halo2/h3_x360_odst_tags.inc").read_bytes()


def test_odsts_disc_maps_translate(binary):
    folder = os.environ.get("HALO_ODST_X360_MAPS")
    if not folder:
        pytest.skip("HALO_ODST_X360_MAPS is not set (a folder of ODST's 360 maps)")
    checked = 0
    for path in sorted(Path(folder).glob("*.map")):
        with open(path, "rb") as file:
            header = file.read(0x3000)
        if header[:4] != b"head" or struct.unpack(">I", header[4:8])[0] != 11:
            continue
        if not header[0x11C:0x11C + 6].startswith(b"13895"):
            continue
        mask = struct.unpack(">I", header[0x46C + 8:0x46C + 12])[0]
        address, size = struct.unpack(">II", header[0x47C + 16:0x47C + 24])
        if not size:
            continue
        offset = (address + mask) & 0xFFFFFFFF
        base, index = struct.unpack(">I", header[0x2E8:0x2EC])[0], struct.unpack(">I", header[0x10:0x14])[0]
        verdict = run(binary, "file", str(path), str(offset), str(size), str(base), str(index))
        assert verdict.startswith("translated"), (path.name, verdict)
        checked += 1
    assert checked
