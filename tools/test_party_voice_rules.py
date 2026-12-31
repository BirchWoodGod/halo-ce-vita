"""Party voice outside a game, its rules (port/linux/src/party_voice_rules.h,
#4200): each pair direct first and through the relay when it can't be,
direct tried again later; a full mesh of the members who listen; paused
while the game's PARTY channel carries everyone who talks; bitrates and
talkers stepped down for big parties under one upload budget.

Needs a C compiler; no game assets.
"""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent


def compiler():
    for name in ("cc", "clang", "gcc"):
        if shutil.which(name):
            return name
    pytest.skip("needs a C compiler")


def test_party_voice_rules(tmp_path):
    built = tmp_path / "party_voice_rules_test"
    subprocess.run([compiler(), "-std=c99", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "port" / "linux" / "src"),
                    str(ROOT / "tools" / "tests" / "party_voice_rules_test.c"), "-o", str(built)], check=True)
    result = subprocess.run([str(built)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip().endswith("PASS")
