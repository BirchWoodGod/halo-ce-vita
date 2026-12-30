"""One bandwidth and relevance module (port/linux/game/net_budget_rules.h,
chupathingyce #4227): Halo 2's trimmed mean, link estimate, players a rate
supports, and the budget's backoff and growth, from Kirk's Halo 2 decomp
(network_bandwidth_estimate.cpp, network_tuning_defaults.cpp)."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent


def test_net_budget_rules(tmp_path):
	compiler = next((name for name in ("cc", "clang", "gcc") if shutil.which(name)), None)
	if not compiler:
		pytest.skip("needs a C compiler")
	built = tmp_path / "net_budget_rules_test"
	subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-I", str(ROOT / "port/linux/game"),
		str(ROOT / "tools/tests/net_budget_rules_test.c"), "-o", str(built)], check=True)
	result = subprocess.run([str(built)], capture_output=True, text=True)
	assert result.returncode == 0, result.stderr
	assert result.stdout.strip() == "ok"
