"""Without lua.scripts, SPV3 mode runs only SPV3's own Lua files as its
installer wrote them (port/common/modes/spv3/host/spv3_installer.c:
spv3_installer_known_lua, asked by port/linux/game/lua_scripting.c). "Its
own" was the file's name, size and CRC-32, and a CRC-32 can be matched by
any file of the right size with four bytes chosen for it. It is now the
file's SHA-256, listed beside each Lua file of the release.

The function and the list are taken from the source and built with the
game's SHA-256. With HALO_SPV3_DATA set to an installed SPV3 data folder
(the one that holds lua/spv3), every listed file there must be known."""
import hashlib
import os
import re
import shutil
import subprocess
import zlib
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
INSTALLER = (ROOT / "port/common/modes/spv3/host/spv3_installer.c").read_text(encoding="utf-8")
ROW = re.compile(r'\{ "([0-9a-f-]+)", "(lua/[^"]+)", (\d+)UL, 0x([0-9a-f]+)UL(?:,\s*"([0-9a-f]*)")? \}')
RELEASE = INSTALLER[INSTALLER.index("static const struct spv3_file spv3_files[] ="):]
RELEASE = RELEASE[:RELEASE.index("#else")]
ROWS = ROW.findall(RELEASE)
MADE_UP = b"-- a file made up for this test\n"

HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "content_sha256.h"
@STRUCT@
static const struct spv3_file spv3_files[] =
{
@ROWS@
	{ "made-up", "lua/spv3/made_up.lua", @SIZE@UL, 0x@CRC@UL, "@SHA@" },
	{ "made-up", "lua/spv3/no_digest.lua", @SIZE@UL, 0x@CRC@UL },
};
@FUNCTION@
int main(int argc, char **argv)
{
	static unsigned char data[1 << 20];
	FILE *file = argc == 3 ? fopen(argv[2], "rb") : NULL;
	size_t size;

	if (!file)
		return 2;
	size = fread(data, 1, sizeof(data), file);
	fclose(file);
	printf("%d\n", spv3_installer_known_lua(argv[1], data, size));
	return 0;
}
"""


def crc_matched(size, crc):
    """size bytes of a script that is not the release's, its last four chosen
    so its CRC-32 is crc"""
    body = (b"-- not the release's file\n" * (size // 26 + 1))[:size - 4]
    # (CRC-32 backwards through the four bytes, from the CRC wanted to the
    # CRC of the body)
    table = [0] * 256
    for index in range(256):
        value = index
        for _ in range(8):
            value = (value >> 1) ^ (0xEDB88320 if value & 1 else 0)
        table[index] = value
    top = {table[index] >> 24: index for index in range(256)}
    have = zlib.crc32(body) ^ 0xFFFFFFFF
    want = crc ^ 0xFFFFFFFF
    indexes = []
    for _ in range(4):
        index = top[want >> 24]
        indexes.append(index)
        want = ((want ^ table[index]) << 8) & 0xFFFFFFFF
    patch = bytearray()
    for index in reversed(indexes):
        patch.append((have ^ index) & 0xFF)
        have = (have >> 8) ^ table[index]
    forged = body + bytes(patch)
    assert len(forged) == size and zlib.crc32(forged) == crc
    return forged


@pytest.fixture(scope="module")
def known(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    directory = tmp_path_factory.mktemp("spv3_known_lua")
    struct = INSTALLER[INSTALLER.index("struct spv3_file\n{"):]
    struct = struct[:struct.index("};") + 2]
    function = INSTALLER[INSTALLER.index("int spv3_installer_known_lua("):]
    function = function[:function.index("\n}\n") + 3]
    rows = "\n".join(line for line in RELEASE.splitlines() if '"lua/' in line or line.startswith('\t\t"'))
    source = directory / "known_lua.c"
    source.write_text(HARNESS.replace("@STRUCT@", struct).replace("@ROWS@", rows).replace("@FUNCTION@", function)
                      .replace("@SIZE@", str(len(MADE_UP))).replace("@CRC@", "%08x" % zlib.crc32(MADE_UP))
                      .replace("@SHA@", hashlib.sha256(MADE_UP).hexdigest()))
    binary = directory / "known_lua"
    subprocess.run([compiler, "-std=c11", "-O1", "-Wall", "-Werror", "-I", str(ROOT / "port/linux/game"),
                    "-o", str(binary), str(source), str(ROOT / "port/common/content/game/content_sha256.c")],
                   check=True, capture_output=True, text=True)

    def ask(relative, data):
        path = directory / "data"
        path.write_bytes(data)
        return subprocess.run([str(binary), relative, str(path)], check=True, capture_output=True,
                              text=True).stdout.strip() == "1"
    return ask


def test_every_lua_file_of_the_release_has_its_digest():
    assert len(ROWS) == RELEASE.count('"lua/') == 49
    for package, target, size, crc, digest in ROWS:
        assert re.fullmatch(r"[0-9a-f]{64}", digest), target


def test_the_file_itself_is_known(known):
    assert known("lua/spv3/made_up.lua", MADE_UP)
    # (the names as Windows' are)
    assert known("LUA\\SPV3\\Made_Up.lua", MADE_UP)
    assert not known("lua/spv3/made_up.lua", MADE_UP[:-1] + b" ")
    assert not known("lua/spv3/made_up.lua", MADE_UP + b"\n")
    assert not known("lua/spv3/other.lua", MADE_UP)
    # (a listed file with no digest is never known)
    assert not known("lua/spv3/no_digest.lua", MADE_UP)


def test_a_file_with_the_right_size_and_crc_is_not_known(known):
    for package, target, size, crc, digest in ROWS[:6]:
        forged = crc_matched(int(size), int(crc, 16))
        assert not known(target, forged), target


def test_the_installed_files_are_known(known):
    data = os.environ.get("HALO_SPV3_DATA")
    if not data:
        pytest.skip("HALO_SPV3_DATA is not set")
    for package, target, size, crc, digest in ROWS:
        content = (Path(data) / target).read_bytes()
        assert known(target, content), target
        assert known(target.replace("/", "\\").upper(), content), target
