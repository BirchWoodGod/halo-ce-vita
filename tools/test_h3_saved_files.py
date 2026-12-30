"""Runs the C tests of Halo 3's Xbox 360 saved files
(port/linux/game/halo2/h3_saved_files.c) through
port/linux/tests/h3_saved_files_test.c, with the build machine's C compiler:
a game variant of every game engine and a map variant written, read back and
written again byte for byte, one found inside a save package's other bytes,
and damaged or foreign files refused with their reasons; and Xbox 360 content
packages (port/linux/game/halo2/h3_package.c) written in every layout a file's
blocks can take - one or two hash tables a level, the second live, split across
the hash tables, out of order - and read back to the same bytes, damaged or
foreign ones refused with their reasons. Every file is the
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
    "sha1_abc", "sha1_two_blocks", "package_game_variant", "package_map_variant", "package_one_table",
    "package_second_table_live", "package_split_by_tables", "package_split_reversed_second", "package_split_one_table",
    "package_reversed", "package_odst", "package_block_damaged", "package_table_damaged", "package_top_damaged", "package_header_damaged",
    "package_cut_short", "package_live", "package_other_title", "package_not_saved_game", "package_disc_kind",
    "package_stale_table", "package_blocks_past_end", "package_noise_file", "package_header_short", "package_kind",
)


@pytest.fixture(scope="module")
def lines(tmp_path_factory):
    cc = next((path for path in map(shutil.which, ("clang", "cc", "gcc")) if path), None)
    if not cc:
        pytest.skip("no C compiler")
    binary = tmp_path_factory.mktemp("h3_saved_files") / "h3_saved_files_test"
    build = subprocess.run(
        [cc, "-std=gnu99", "-Wall", "-Wextra", "-Werror", "-O1", "-g",
         str(LINUX / "tests" / "h3_saved_files_test.c"), str(HALO2 / "h3_saved_files.c"), str(HALO2 / "h3_package.c"), "-lm", "-o", str(binary)],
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
    for unit in ("h3_saved_files.c", "h3_package.c", "h3_import.c"):
        assert "port/linux/game/halo2/" + unit in modules
