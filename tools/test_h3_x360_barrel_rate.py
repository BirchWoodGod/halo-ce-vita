"""The Xbox 360 map reader rebuilds a tag in MCC's layout
(port/linux/game/halo2/h3_x360.c). A weapon barrel paced by its fire recovery
has no rate of its own: 0 rounds a second in the 360's files, 30 in MCC's.
The reader writes MCC's 30 for the 360's 0, so that a maker sees one value
whichever file set a map came from; any other rate is kept.

h3_x360.c is compiled as it is, with the output budget test's stand-ins for
the game's headers, and given a section made here: one weapon tag with two
barrels. Nothing is read from a game file."""
import shutil
import subprocess

import pytest

from test_h3_x360_output_budget import CSERIES, HEAP, UNIT

HARNESS = r"""
#include "h3_x360.c"
#undef realloc
#undef calloc

static void put32(unsigned char *p, unsigned long value)
{
	p[0] = (unsigned char)(value >> 24); p[1] = (unsigned char)(value >> 16); p[2] = (unsigned char)(value >> 8); p[3] = (unsigned char)value;
}

static unsigned long get32(unsigned char const *p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

/* a weapon tag at 0x1000 whose barrels (the 360's block at 0x45C, 0x134
each) are two at 0x2000: the first with no rate, the second 15 rounds a
second (0x41700000); the four rates of MCC's barrels printed as words */
int main(void)
{
	struct h3x_section section;
	char why[128] = "";
	unsigned long size = 0x4000, barrels, k;
	unsigned char *tags = calloc(1, size + 16);

	if (!tags)
		return 2;
	tags[0x103] = 1;
	tags[0x106] = 0x02;
	tags[0x10B] = 1;
	tags[0x10E] = 0x03;
	put32(tags + 0x200, 'weap');
	tags[0x306] = 0x10;
	put32(tags + 0x1000 + 0x45C, 2);
	put32(tags + 0x1000 + 0x45C + 4, 0x2000);
	put32(tags + 0x2000 + 0x134 + 4, 0x41700000UL);
	put32(tags + 0x2000 + 0x134 + 8, 0x41700000UL);
	if (!h3x_translate(tags, size, 0, 0x100, FALSE, &section, why, sizeof(why)) || section.tag_count < 1 || !section.tag_addresses[0])
	{
		printf("refused %s\n", why);
		return 1;
	}
	if (get32(section.data + section.tag_addresses[0] + MCC_WEAP_BARRELS) != 2)
		return 3;
	barrels = get32(section.data + section.tag_addresses[0] + MCC_WEAP_BARRELS + 4) << 2;
	for (k = 0; k < 2; k++)
	{
		unsigned char const *rate = section.data + barrels + H3X_BARREL_SIZE * k + H3X_BARREL_ROUNDS_PER_SECOND;

		printf("%08lx %08lx ", get32(rate), get32(rate + 4));
	}
	printf("\n");
	return 0;
}
"""


@pytest.fixture(scope="module")
def binary(tmp_path_factory):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    directory = tmp_path_factory.mktemp("h3_x360_barrels")
    (directory / "cseries.h").write_text(CSERIES)
    (directory / "h2_heap.h").write_text(HEAP)
    source = directory / "harness.c"
    source.write_text(HARNESS)
    (directory / "h3_x360.c").write_text(UNIT.read_text(encoding="utf-8"))
    out = directory / "harness"
    subprocess.run([cc, "-std=gnu99", "-O1", "-w", "-I", str(directory), "-I", str(UNIT.parent),
                    "-o", str(out), str(source)], check=True)
    return out


def test_a_barrel_with_no_rate_gets_mccs_thirty_and_another_keeps_its_own(binary):
    result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=60)
    assert result.returncode == 0, result.stdout
    # (30.0 is 0x41F00000, 15.0 is 0x41700000)
    assert result.stdout.split() == ["41f00000", "41f00000", "41700000", "41700000"]
