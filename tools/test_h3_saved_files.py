"""Runs the C tests of Halo 3's Xbox 360 saved files
(port/linux/game/halo2/h3_saved_files.c) through
port/linux/tests/h3_saved_files_test.c, with the build machine's C compiler:
a game variant of every game engine and a map variant written, read back and
written again byte for byte, one found inside a save package's other bytes,
and damaged or foreign files refused with their reasons. Every file is the
test's own; no player's or game's file is used.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
LINUX = ROOT / "port" / "linux"
HALO2 = LINUX / "game" / "halo2"

EXPECTED = (
    "crc32", "game_variant_2_bytes", "game_variant_10_fields", "game_variant_slayer_own", "game_variant_engine",
    "game_variant_traits", "game_variant_version", "map_variant_bytes", "map_variant_fields", "package_found",
    "package_split", "map_variant_end_total", "map_variant_quota", "map_variant_place", "map_variant_axes",
    "map_variant_crc_right", "map_variant_crc_wrong", "map_variant_signed", "collection_map_variant",
    "foreign_bytes", "little_endian",
)


@pytest.fixture(scope="module")
def lines(tmp_path_factory):
    cc = next((path for path in map(shutil.which, ("clang", "cc", "gcc")) if path), None)
    if not cc:
        pytest.skip("no C compiler")
    binary = tmp_path_factory.mktemp("h3_saved_files") / "h3_saved_files_test"
    build = subprocess.run(
        [cc, "-std=gnu99", "-Wall", "-Wextra", "-Werror", "-O1", "-g",
         str(LINUX / "tests" / "h3_saved_files_test.c"), str(HALO2 / "h3_saved_files.c"), "-lm", "-o", str(binary)],
        capture_output=True, text=True,
    )
    assert build.returncode == 0, build.stdout + build.stderr
    result = subprocess.run([str(binary)], capture_output=True, text=True, timeout=60)
    assert result.returncode == 0, result.stdout + result.stderr
    return result.stdout.splitlines()


def test_no_failures(lines):
    assert not [line for line in lines if line.startswith("FAIL")]


@pytest.mark.parametrize("name", EXPECTED)
def test_check_ran(lines, name):
    assert "ok " + name in lines


def test_listed():
    modules = (ROOT / "tools" / "modules.txt").read_text(encoding="utf-8")
    for unit in ("h3_saved_files.c", "h3_import.c"):
        assert "port/linux/game/halo2/" + unit in modules
