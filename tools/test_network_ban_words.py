"""What a banned player of ours is told (port/linux/src/network_ban_words.h,
chupathingyce #4132): the ban's kind, when it ends, and how to appeal."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent


def test_network_ban_words(tmp_path):
	compiler = next((name for name in ("cc", "clang", "gcc") if shutil.which(name)), None)
	if not compiler:
		pytest.skip("needs a C compiler")
	built = tmp_path / "network_ban_words_test"
	subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-I", str(ROOT / "port/linux/src"),
		str(ROOT / "tools/tests/network_ban_words_test.c"), "-o", str(built)], check=True)
	result = subprocess.run([str(built)], capture_output=True, text=True)
	assert result.returncode == 0, result.stderr
	assert result.stdout.strip() == "ok"
