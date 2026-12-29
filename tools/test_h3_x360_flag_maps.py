"""The Xbox 360 map reader rebuilds a tag in MCC's layout
(port/linux/game/halo2/h3_x360.c with the tables of h3_x360_tags.inc). Some
flags fields do not have their bits at the same places in the two: MCC took
bits out and put bits in (a weapon's "can be dual wielded" is bit 22 on the
360 and bit 16 in MCC's; an object's bits 9 and 11..15 are 8 and 9..13). The
tables give such a field a map and the reader writes each bit at MCC's place.
An enum MCC numbers otherwise (the damage reporting type) has a list of MCC's
values in the same way.

h3_x360.c is compiled as it is, with the output budget test's stand-ins for
the game's headers, and given a section made here: one weapon tag with bits
set in its three flags fields. Nothing is read from a game file."""
import shutil
import subprocess

import pytest

from test_h3_x360_output_budget import CSERIES, HEAP, UNIT

HARNESS = r"""
#include "h3_x360.c"
#undef realloc
#undef calloc

static void put(unsigned char *tags, unsigned long at, unsigned long value, int size)
{
	int k;

	for (k = 0; k < size; k++)
		tags[at + k] = (unsigned char)(value >> (8 * (size - 1 - k)));
}

static unsigned long get(unsigned char const *p, int size)
{
	unsigned long value = 0;
	int k;

	for (k = 0; k < size; k++)
		value |= (unsigned long)p[k] << (8 * k);
	return value;
}

/* argv: the 360's offset, MCC's, the field's size, the value: a weapon tag
with that value there, translated; MCC's field printed. With no arguments,
the tables checked: every map's bits go to different places, every mapped
field is 1, 2 or 4 bytes and names a map */
int main(int argc, char **argv)
{
	struct h3x_section section;
	char why[128] = "";
	unsigned long size = 0x4000, x360, mcc, value;
	unsigned char *tags = calloc(1, size + 16);
	int width;
	long i, a, b;

	if (!tags)
		return 2;
	if (argc != 5)
	{
		long maps = (long)(sizeof(h3x_flag_maps) / sizeof(h3x_flag_maps[0])), mapped = 0;

		for (i = 0; i < maps; i++)
		{
			for (a = 0; a < 32; a++)
			{
				for (b = a + 1; b < 32; b++)
				{
					if (h3x_flag_maps[i][a] >= 0 && h3x_flag_maps[i][a] == h3x_flag_maps[i][b])
						return 3;
				}
				if (h3x_flag_maps[i][a] > 31)
					return 3;
			}
		}
		for (i = 0; i < (long)(sizeof(h3x_fields) / sizeof(h3x_fields[0])); i++)
		{
			struct h3x_field const *f = &h3x_fields[i];

			if (f->kind != K_FLAGS)
				continue;
			mapped++;
			if ((f->size != 1 && f->size != 2 && f->size != 4) || f->child < 0 || f->child >= maps)
				return 4;
		}
		printf("%ld %ld\n", maps, mapped);
		return 0;
	}
	x360 = strtoul(argv[1], NULL, 0);
	mcc = strtoul(argv[2], NULL, 0);
	width = atoi(argv[3]);
	value = strtoul(argv[4], NULL, 0);
	/* the index at 0x100: one group at 0x200, one tag at 0x300, the tag at 0x1000 */
	tags[0x103] = 1;
	tags[0x106] = 0x02;
	tags[0x10B] = 1;
	tags[0x10E] = 0x03;
	put(tags, 0x200, 'weap', 4);
	tags[0x306] = 0x10;
	put(tags, 0x1000 + x360, value, width);
	if (!h3x_translate(tags, size, 0, 0x100, FALSE, &section, why, sizeof(why)) || section.tag_count < 1 || !section.tag_addresses[0])
	{
		printf("refused %s\n", why);
		return 1;
	}
	printf("%lu\n", get(section.data + section.tag_addresses[0] + mcc, width));
	return 0;
}
"""


@pytest.fixture(scope="module")
def binary(tmp_path_factory):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    directory = tmp_path_factory.mktemp("h3_x360_flags")
    (directory / "cseries.h").write_text(CSERIES)
    (directory / "h2_heap.h").write_text(HEAP)
    source = directory / "harness.c"
    source.write_text(HARNESS)
    (directory / "h3_x360.c").write_text(UNIT.read_text(encoding="utf-8"))
    out = directory / "harness"
    subprocess.run([cc, "-std=gnu99", "-O1", "-w", "-I", str(directory), "-I", str(UNIT.parent),
                    "-o", str(out), str(source)], check=True)
    return out


def translated(binary, x360, mcc, width, value):
    result = subprocess.run([str(binary), hex(x360), hex(mcc), str(width), hex(value)], capture_output=True, text=True, timeout=60)
    assert result.returncode == 0, result.stdout
    return int(result.stdout.strip())


def test_the_tables_maps_are_sound(binary):
    result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=60)
    assert result.returncode == 0, result.returncode
    maps, mapped = (int(n) for n in result.stdout.split())
    # (an object's, a unit's, an item's, a weapon's, a placement's and an effect's; the objects' groups and the
    # scenario's placement blocks)
    assert maps >= 6 and mapped >= 30


def test_a_weapons_flags_go_to_mccs_bits(binary):
    # the weapon's own flags (the 360's at 0x1AC, MCC's at 0x18C): "can be dual wielded" 22 -> 16,
    # "must be readied" 3 -> 0, "strict deviation angle" 31 -> 25; the 360's bit 0 has no MCC bit
    assert translated(binary, 0x1AC, 0x18C, 4, 1 << 22) == 1 << 16
    assert translated(binary, 0x1AC, 0x18C, 4, (1 << 3) | (1 << 31) | 1) == (1 << 0) | (1 << 25)


def test_an_objects_and_an_items_flags_go_to_mccs_bits(binary):
    # the object's flags (16 bits at 2 in both): 0..7 stay, 8 and 10 are gone, 9 -> 8, 11..15 -> 9..13
    assert translated(binary, 0x2, 0x2, 2, 0x00FF) == 0x00FF
    assert translated(binary, 0x2, 0x2, 2, (1 << 8) | (1 << 9) | (1 << 10) | (1 << 14)) == (1 << 8) | (1 << 12)
    # the item's flags (at 0xF8 in both): "crate style collision filter" 3 -> 1
    assert translated(binary, 0xF8, 0xF8, 4, (1 << 0) | (1 << 3)) == (1 << 0) | (1 << 1)


def test_a_field_with_no_map_is_copied(binary):
    # (the object's bounding radius' word at 4: byte order only)
    assert translated(binary, 0x4, 0x4, 4, 0x3F800000) == 0x3F800000


def test_a_damage_reporting_type_gets_mccs_number(binary):
    # the weapon's melee damage reporting type (a byte, the 360's at 0x33C, MCC's at 0x31C): the same up to 43,
    # two less from 46 (the Warthog's 46 is MCC's 44, the Chopper's 52 is 50); NONE and values past the list kept
    assert translated(binary, 0x33C, 0x31C, 1, 25) == 25
    assert translated(binary, 0x33C, 0x31C, 1, 43) == 43
    assert translated(binary, 0x33C, 0x31C, 1, 46) == 44
    assert translated(binary, 0x33C, 0x31C, 1, 52) == 50
    assert translated(binary, 0x33C, 0x31C, 1, 60) == 58
    assert translated(binary, 0x33C, 0x31C, 1, 0xFF) == 0xFF
