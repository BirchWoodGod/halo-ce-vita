"""Delta's network bans at a join (port/linux/src/network_ban_rules.h,
chupathingyce #4131): play and lock bans refuse, voice and chat bans mute,
a ban follows the title it names or every title, ended bans are none, and a
joiner without a Delta identity or a host without an answer is let in."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent


def test_network_ban_rules(tmp_path):
	compiler = next((name for name in ("cc", "clang", "gcc") if shutil.which(name)), None)
	if not compiler:
		pytest.skip("needs a C compiler")
	built = tmp_path / "network_ban_rules_test"
	subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-I", str(ROOT / "port/linux/src"),
		str(ROOT / "tools/tests/network_ban_rules_test.c"), "-o", str(built)], check=True)
	result = subprocess.run([str(built)], capture_output=True, text=True)
	assert result.returncode == 0, result.stderr
	assert result.stdout.strip() == "ok"
