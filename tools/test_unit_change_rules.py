"""Halo 1 on Delta sends unit states as changes (port/linux/game/
unit_change_rules.h, chupathingyce #4228): when the host sends a unit, and
how a receiver takes a correction, by Halo 2's limits
(simulation_object_correction_choice.cpp in Kirk's decomp)."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent


def test_unit_change_rules(tmp_path):
	compiler = next((name for name in ("cc", "clang", "gcc") if shutil.which(name)), None)
	if not compiler:
		pytest.skip("needs a C compiler")
	built = tmp_path / "unit_change_rules_test"
	subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-Wimplicit-fallthrough", "-I",
		str(ROOT / "port/linux/game"), str(ROOT / "tools/tests/unit_change_rules_test.c"), "-o", str(built)],
		check=True)
	result = subprocess.run([str(built)], capture_output=True, text=True)
	assert result.returncode == 0, result.stderr
	assert result.stdout.strip() == "ok"
