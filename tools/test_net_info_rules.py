"""The network info overlay's numbers (port/linux/game/net_info_rules.h,
drawn by latency_meter.c with display.net_info): the host's ticks that never
came as loss, bytes as kbit/s, and the NAT's kind in Xbox Live's words."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
GAME = ROOT / "port" / "linux" / "game"


def compiler():
	for name in ("cc", "clang", "gcc"):
		if shutil.which(name):
			return name
	pytest.skip("needs a C compiler")


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	built = tmp_path_factory.mktemp("net_info_rules") / "net_info_rules_test"
	subprocess.run([compiler(), "-std=c99", "-Wall", "-Werror", "-I", str(GAME),
		str(ROOT / "tools/tests/net_info_rules_test.c"), "-o", str(built)], check=True)
	return built


def run(program, *args):
	return subprocess.run([str(program), *map(str, args)], capture_output=True, text=True, check=True).stdout.strip()


@pytest.mark.parametrize("ticks, expected", [
	# (every tick: no loss)
	([1, 2, 3, 4, 5], "5 0 0"),
	# (one in ten missing)
	([1, 2, 3, 4, 6, 7, 8, 9, 10], "9 1 10"),
	# (a tick that came late counts for nothing: it stays lost)
	([1, 2, 4, 3, 5], "4 1 20"),
	# (a long gap is a level loading, not loss)
	([1, 2, 500, 501], "4 0 0"),
	# (none heard)
	([], "0 0 -1"),
])
def test_ticks_heard_and_lost(program, ticks, expected):
	assert run(program, "ticks", *ticks) == expected


@pytest.mark.parametrize("heard, skipped, expected", [
	(30, 0, "0"), (29, 1, "3"), (1, 1, "50"), (0, 0, "-1"), (0, 5, "-1"),
])
def test_loss_percent(program, heard, skipped, expected):
	assert run(program, "loss", heard, skipped) == expected


@pytest.mark.parametrize("size, milliseconds, expected", [
	(0, 1000, "0"), (1000, 1000, "8"), (5000, 2000, "20"), (125, 1000, "1"), (1000, 0, "0"),
])
def test_kbits(program, size, milliseconds, expected):
	assert run(program, "kbits", size, milliseconds) == expected


@pytest.mark.parametrize("facts, expected", [
	((1, 0, 1, 2), "Open"),
	# (forwarded wins over two ports seen)
	((1, 1, 1, 2), "Open"),
	((0, 1, 0, 2), "Strict"),
	((0, 0, 1, 2), "Moderate"),
	((0, 0, 1, 1), "Moderate"),
	# (still looking, or nobody answered)
	((0, 0, 0, 1), "--"),
	((0, 0, 1, 0), "--"),
])
def test_nat_kind(program, facts, expected):
	assert run(program, "nat", *facts) == expected
