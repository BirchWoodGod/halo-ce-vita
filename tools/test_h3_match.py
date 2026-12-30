"""Runs the C tests of Halo 3's matchmaking lobby
(port/linux/game/halo2/h3_match.c) over a fake Guide
(port/linux/tests/h3_match_test.c), with the build machine's C compiler,
and checks that both of Halo 3's front ends use it.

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


def test_h3_match(tmp_path):
    """the lobby's states, picks, lines and actions, warnings as errors"""
    cc = next((path for path in map(shutil.which, ("clang", "cc", "gcc")) if path), None)
    if not cc:
        pytest.skip("no C compiler")
    binary = tmp_path / "h3_match_test"
    build = subprocess.run(
        [cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-O1", "-DH3_MATCH_TEST",
         str(LINUX / "tests" / "h3_match_test.c"), str(HALO2 / "h3_match.c"), "-o", str(binary)],
        capture_output=True, text=True,
    )
    assert build.returncode == 0, build.stdout + build.stderr
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout + result.stderr


def test_both_front_ends_use_it():
    full = (HALO2 / "h3_menu.c").read_text(encoding="utf-8")
    basic = (HALO2 / "h3_menu_basic.c").read_text(encoding="utf-8")
    for text in (full, basic):
        for call in ("h3_match_view(", "h3_match_start()", "h3_match_cancel()", "h3_match_choose("):
            assert call in text
    # (the 360's own screens: its playlist picker and its search screen, from mainmenu.map)
    assert "ui\\\\halox\\\\matchmaking\\\\matchmaking_searching" in full
    assert "SELECT MATCHMAKING PLAYLIST" in full
    modules = (ROOT / "tools" / "modules.txt").read_text(encoding="utf-8")
    assert "port/linux/game/halo2/h3_match.c" in modules


def test_text_is_public_safe():
    for path in (HALO2 / "h3_match.c", HALO2 / "h3_match.h", LINUX / "tests" / "h3_match_test.c"):
        text = path.read_text(encoding="utf-8")
        for word in ("/Volumes", "NVMe", "puma", "owner", "Claude", "127.0.0.1"):
            assert word not in text, (path.name, word)
