"""Halo 2's host-decided shots, first part (port/linux/game/halo2/
h2_fire_event_rules.h, chupathingyce #4116): the fire event's 32 bytes both
ways, and the host's checks (the shooter's, alive, its weapon, its origin
near the eye, a unit direction, no tick from the future, no faster than the
weapon fires)."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent


def test_h2_fire_event_rules(tmp_path):
	compiler = next((name for name in ("cc", "clang", "gcc") if shutil.which(name)), None)
	if not compiler:
		pytest.skip("needs a C compiler")
	built = tmp_path / "h2_fire_event_rules_test"
	subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-I", str(ROOT / "port/linux/game/halo2"),
		str(ROOT / "tools/tests/h2_fire_event_rules_test.c"), "-o", str(built)], check=True)
	result = subprocess.run([str(built)], capture_output=True, text=True)
	assert result.returncode == 0, result.stderr
	assert result.stdout.strip() == "ok"
