"""Runs the C tests of the Steam sign-in window's layout and its link
(port/common/ui/host/guide_layout.c, port/linux/tests/guide_layout_test.c),
with the build machine's C compiler. The unit has no SDL, game or file
system dependency, so it compiles anywhere.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent


def test_guide_layout(tmp_path):
    """the QR window and the password form never overlap or leave their
    window, and only Steam's own sign-in link is opened or shown"""
    cc = next((path for path in map(shutil.which, ("clang", "cc", "gcc")) if path), None)
    if not cc:
        pytest.skip("no C compiler")
    binary = tmp_path / "guide_layout_test"
    build = subprocess.run(
        [cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-O1",
         str(ROOT / "port" / "linux" / "tests" / "guide_layout_test.c"),
         str(ROOT / "port" / "common" / "ui" / "host" / "guide_layout.c"),
         "-o", str(binary)],
        capture_output=True, text=True,
    )
    assert build.returncode == 0, build.stdout + build.stderr
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout + result.stderr
