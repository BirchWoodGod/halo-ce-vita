"""Tests that map sharing never sends a file of SPV3's folder
(port/linux/game/map_share_host.c's host_path_shared, taken from the source
and compiled alone): SPV3's files are the player's own copy, so a host's
answer for them is "unavailable".
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = (ROOT / "port" / "linux" / "game" / "map_share_host.c").read_text(encoding="utf-8")
HEADER = (ROOT / "port" / "linux" / "include" / "spv3_mode.h").read_text(encoding="utf-8")

SHARED = [
    "d:\\maps_ce\\bigass.map",
    "d:\\maps_ce\\bigass_1a2b3c4d.map",
    "d:\\maps\\bloodgulch.map",
    "d:\\maps_os\\some_map.yelo",
    # (a folder that only starts like SPV3's is another folder)
    "d:\\maps_spv3_fan\\some_map.map",
    "d:\\maps_spv\\some_map.map",
]
REFUSED = [
    "",
    "d:\\maps_spv3\\spv3a10.yelo",
    "d:\\maps_spv3\\ui.yelo",
    "d:\\maps_spv3\\some_map.map",
    "d:\\maps_spv3\\bink\\attract.bik",
    "D:\\MAPS_SPV3\\SPV3A10.YELO",
    "d:/maps_spv3/spv3a10.yelo",
    "d:\\Maps_Spv3/spv3a10.yelo",
]


def function(name):
    match = re.search(r"^static boolean " + name + r"\(\n[^{]*\{", SOURCE, re.M)
    return SOURCE[match.start():SOURCE.index("\n}\n", match.end()) + 3]


def test_no_file_of_spv3s_folder_is_shared(tmp_path):
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    folder = re.search(r"^#define SPV3_MODE_FOLDER .*$", HEADER, re.M).group(0)
    main = ("int main(int argc, char **argv)\n{\n\tint index;\n\tfor (index = 1; index < argc; index++)\n"
            "\t\tprintf(\"%d\\n\", host_path_shared(argv[index]));\n"
            "\tprintf(\"%d\\n\", host_path_shared(NULL));\n\treturn 0;\n}\n")
    (tmp_path / "test.c").write_text("#include <stdio.h>\n#include <string.h>\ntypedef unsigned char boolean;\n"
        "#define TRUE 1\n#define FALSE 0\n" + folder + "\n" + function("host_path_shared") + main, encoding="utf-8")
    subprocess.run([compiler, "-std=gnu99", "-Wall", "-Werror", "-o", str(tmp_path / "test"), str(tmp_path / "test.c")],
        check=True)
    paths = SHARED + REFUSED
    output = subprocess.run([str(tmp_path / "test"), *paths], check=True, capture_output=True, text=True).stdout.split()
    results = dict(zip(paths, output))
    assert [path for path in SHARED if results[path] != "1"] == []
    assert [path for path in REFUSED if results[path] != "0"] == []
    assert output[-1] == "0"


def test_the_host_checks_every_file_it_would_offer():
    """host_current_file is the one place a shared file's path comes from:
    it asks host_path_shared, and shares nothing in SPV3 mode."""
    body = function("host_current_file")
    assert "host_path_shared(path)" in body
    assert "spv3_mode_active()" in body
    assert body.index("spv3_mode_active()") < body.index("map_family_find_version(")
    assert len(re.findall(r"\bmap_family_find_version\(", SOURCE)) == 1
    assert len(re.findall(r"\bmap_share_catalog_file\(", SOURCE)) == 1
