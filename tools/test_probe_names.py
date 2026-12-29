"""The probe's answer (port/common/server/host/probe.c: `probe: {...}`) is read by
other programs as UTF-8 JSON, whatever the game it reached calls itself. A
game's name is UTF-16 and can hold half a surrogate pair; a map's name is
bytes of no set encoding. Both came out as bytes that are not UTF-8, and
the reader's decode failed.

utf8_name now writes a surrogate pair as its one character and half a pair
as U+FFFD; json_text passes well-formed UTF-8 through and writes any other
high byte as the escape of its value.

utf8_sequence, json_text and utf8_name are taken from the source and run on
names of each kind; every line they give must decode and parse."""
import json
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
PROBE = (ROOT / "port" / "common" / "server" / "host" / "probe.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define wchar_t unsigned short
@FUNCTIONS@
static void name_line(unsigned short const *name, long length)
{
	char text[16 * 3 + 1];
	char escaped[sizeof(text) * 2];

	utf8_name(name, length, text, sizeof(text));
	json_text(escaped, sizeof(escaped), text);
	printf("{\"name\": \"%s\"}\n", escaped);
}
static void map_line(char const *map)
{
	char escaped[0x80 * 6 + 8];

	json_text(escaped, sizeof(escaped), map);
	printf("{\"map\": \"%s\"}\n", escaped);
}
int main(void)
{
	static unsigned short const plain[16] = { 'B', 'l', 'o', 'o', 'd', ' ', 0xE9, 0x4E2D };
	static unsigned short const pair[16] = { 'a', 0xD83D, 0xDE00, 'b' };
	static unsigned short const high_alone[16] = { 'a', 0xD83D, 'b' };
	static unsigned short const low_alone[16] = { 0xDE00, 'b' };
	static unsigned short const full[16] = { 0xD83D, 0xDE00, 0xD83D, 0xDE00, 0xD83D, 0xDE00, 0xD83D, 0xDE00,
		0xD83D, 0xDE00, 0xD83D, 0xDE00, 0xD83D, 0xDE00, 0xD83D, 0xD83D };
	static unsigned short const quoted[16] = { '"', '\\', 9, 'x' };
	char long_map[0x80];

	name_line(plain, 16);
	name_line(pair, 16);
	name_line(high_alone, 16);
	name_line(low_alone, 16);
	name_line(full, 16);
	name_line(quoted, 16);
	map_line("bloodgulch");
	map_line("caf\xC3\xA9");                 /* well-formed: as it is */
	map_line("caf\xE9");                     /* a lone high byte */
	map_line("a\xC3");                       /* a character cut short by the end */
	map_line("a\xE4\xB8z");                  /* cut short by a plain character */
	map_line("\xC0\xAF\xED\xA0\x80\xF5\x80\x80\x80"); /* overlong, a surrogate, out of range */
	map_line("\xF0\x9F\x98\x80");            /* four bytes, well-formed */
	memset(long_map, 0xFF, sizeof(long_map) - 1);
	long_map[sizeof(long_map) - 1] = 0;
	map_line(long_map);
	return 0;
}
"""


@pytest.fixture(scope="module")
def lines(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    directory = tmp_path_factory.mktemp("probe_names")
    source = directory / "probe_names.c"
    source.write_text(HARNESS.replace("@FUNCTIONS@", "\n".join(
        function(PROBE, name) for name in ("utf8_sequence", "json_text", "utf8_name"))))
    binary = directory / "probe_names"
    subprocess.run([compiler, "-std=c99", "-O1", "-Wall", "-Werror", "-Wno-unused-function", "-o", str(binary), str(source)],
                   check=True, capture_output=True, text=True)
    output = subprocess.run([str(binary)], check=True, capture_output=True).stdout
    # (strict: what a reader of the probe does)
    return [json.loads(line.decode("utf-8")) for line in output.splitlines()]


def test_names(lines):
    names = [line["name"] for line in lines if "name" in line]
    assert names == [
        "Blood é中",
        "a\U0001F600b",
        "a�b",
        "�b",
        "\U0001F600" * 7 + "��",
        '"\\\tx',
    ]


def test_maps(lines):
    maps = [line["map"] for line in lines if "map" in line]
    assert maps[:7] == [
        "bloodgulch",
        "café",
        "café",
        "aÃ",
        "aä¸z",
        "À¯í \u0080õ\u0080\u0080\u0080",
        "\U0001F600",
    ]
    # (the longest map name of nothing but stray bytes: whole, and still text)
    assert maps[7] == "ÿ" * 0x7F


def test_every_line_is_utf8_json(lines):
    assert len(lines) == 14
    for line in lines:
        json.dumps(line).encode("utf-8")


def test_the_answer_has_room_for_the_longest_names():
    report = function(PROBE, "report")
    assert "char escaped_map[0x80 * 6 + 8];" in report
    assert "char json[2048];" in report
