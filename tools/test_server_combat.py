"""Runs the C tests of the dedicated server's combat log (server/tests/
combat_log_test.c: port/common/server/host/combat_log.c and server/platform/
combat_log_file.c) with the build machine's C compiler, under
AddressSanitizer and UndefinedBehaviorSanitizer where it has them. The
units have no game, SDL or socket dependency, so they compile anywhere
POSIX.

Then checks that the combat log stays an observer: its hooks in the game's
units (game_events.c) are the server program's alone (HALO_SERVER), and no
unit of the simulation (source/) calls it.

    python3 -m pytest tools/test_server_combat.py
"""
import os
import re
import shutil
import subprocess
from pathlib import Path

import pytest

from tools import fuzz_support  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
SOURCES = [
    ROOT / "server" / "tests" / "combat_log_test.c",
    ROOT / "port" / "common" / "server" / "host" / "combat_log.c",
    ROOT / "server" / "platform" / "combat_log_file.c",
]
SANITIZERS = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]


def compiler():
    for name in ("clang", "cc", "gcc"):
        path = shutil.which(name)
        if path:
            return path
    return None


def build(cc, binary, extra):
    return subprocess.run(
        [cc, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-O1", "-g", "-DCOMBAT_LOG_TEST", *extra,
         *(str(source) for source in SOURCES), "-lm", "-o", str(binary)],
        capture_output=True, text=True,
    )


def test_combat_log(tmp_path):
    """Builds the units with their tests, warnings as errors (sanitized if the
    compiler can), and runs them in a folder of their own."""
    cc = compiler()
    if not cc:
        pytest.skip("no C compiler")
    if os.name != "posix":
        pytest.skip("the tests' file checks are POSIX's")
    binary = tmp_path / "combat_log_test"
    result = build(cc, binary, SANITIZERS)
    if result.returncode != 0:
        fuzz_support.fallback("no sanitizer runtime")
        result = build(cc, binary, [])
    assert result.returncode == 0, result.stdout + result.stderr
    files = tmp_path / "files"
    run = subprocess.run([str(binary), str(files)], capture_output=True, text=True)
    assert run.returncode == 0, run.stdout + run.stderr
    assert " 0 failures" in run.stdout


def test_hooks_are_the_servers_alone():
    """game_events.c's calls into the combat log each sit inside #ifdef
    HALO_SERVER, and the simulation's own units never call it."""
    text = (ROOT / "port" / "linux" / "game" / "game_events.c").read_text(encoding="utf-8")
    calls = [match.start() for match in re.finditer(r"\bserver_combat_\w+\(", text)]
    assert len(calls) >= 6, "game_events.c should declare and call the three hooks"
    for start in calls:
        before = text[:start]
        opened = before.rfind("#ifdef HALO_SERVER")
        closed = before.rfind("#endif")
        assert opened > closed, f"a server_combat_ call outside #ifdef HALO_SERVER at offset {start}"
    for path in (ROOT / "source").rglob("*.[ch]"):
        assert "server_combat_" not in path.read_text(encoding="utf-8", errors="replace"), path
