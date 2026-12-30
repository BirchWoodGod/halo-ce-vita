"""Tests where the pause menu offers CHANGE TEAMS and how the ask goes
(port/linux/game/team_change_route.h) through
port/linux/tests/team_change_route_test.c: a Chupathingy host's rules over
Delta, and an OpenCE host's own rule (a team game on a Custom Edition or MCC
map with auto team balance off, not Infection) through the stock player
settings message.
"""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "port" / "linux" / "tests" / "team_change_route_test.c"


def compiler():
    for name in ("clang", "cc", "gcc"):
        path = shutil.which(name)
        if path:
            return path
    return None


def test_team_change_route(tmp_path):
    cc = compiler()
    if not cc:
        pytest.skip("no C compiler")
    harness = tmp_path / "team_change_route_test"
    subprocess.run([cc, "-std=gnu99", "-Wall", "-Wextra", "-Werror", "-O1", "-o", str(harness), str(SOURCE)], check=True)
    result = subprocess.run([str(harness)], capture_output=True, text=True, timeout=60)
    print(result.stdout)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "FAIL" not in result.stdout
