"""Target rewind for host-decided shots (port/linux/game/target_rewind_rules.h,
chupathingyce #4226): the cap of about 200 ms at 30 and 60 ticks a second,
ticks that wrap, and where a target was between kept ticks."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent


def test_target_rewind_rules(tmp_path):
	compiler = next((name for name in ("cc", "clang", "gcc") if shutil.which(name)), None)
	if not compiler:
		pytest.skip("needs a C compiler")
	built = tmp_path / "target_rewind_rules_test"
	subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-I", str(ROOT / "port/linux/game"),
		str(ROOT / "tools/tests/target_rewind_rules_test.c"), "-o", str(built), "-lm"], check=True)
	result = subprocess.run([str(built)], capture_output=True, text=True)
	assert result.returncode == 0, result.stderr
	assert result.stdout.strip() == "ok"
