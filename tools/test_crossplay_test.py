"""Tests tools/crossplay_test.py's handling of the builds themselves, with
stand-in programs (shell scripts) for the games, no build and no maps:

- an OpenCE build-616 launcher (build/linux/halo) runs its game
  (build/linux/opence) in each copy, whichever of the two --theirs names;
- a copy that exits at once is reported as "the build did not start", not
  as a version refusal.

    python3 -m pytest -q tools/test_crossplay_test.py
"""
import argparse
import json
import os
import stat
import subprocess
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import crossplay_test  # noqa: E402

# a build-616 launcher: starts the opence beside it, or says it isn't there
LAUNCHER = """#!/bin/sh
here=$(dirname "$0")
[ -x "$here/opence" ] || { echo "Expected the opence executable beside halo." >&2; exit 1; }
exec "$here/opence" "$@"
"""
GAME = """#!/bin/sh
echo "opence running"
exec sleep 60
"""
OURS = """#!/bin/sh
echo "ours running"
exec sleep 60
"""


def program(path, text):
    path.write_text(text)
    path.chmod(path.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    return path


@pytest.fixture
def quick(monkeypatch):
    # (a direction whose host plays no game ends at NO_GAME_LIMIT)
    monkeypatch.setattr(crossplay_test, "NO_GAME_LIMIT", 3)


def run(tmp_path, theirs, ours):
    maps = tmp_path / "maps"
    maps.mkdir(exist_ok=True)
    args = argparse.Namespace(ours=str(ours), theirs=str(theirs), server=None, maps=str(maps), map="bloodgulch",
        only=["theirs-host"], no_baseline=True, work=str(tmp_path / "work"), out=str(tmp_path / "result.json"),
        ours_table=None, ours_seed=None, theirs_seed=None, ce_maps=None, ours_label="ours", theirs_label="theirs",
        start_delay=None, join_delay=None, address_base=None)
    status = crossplay_test.run(args)
    result = json.loads((tmp_path / "result.json").read_text())
    return status, result, tmp_path / "work" / "theirs-host"


def build(tmp_path, with_game=True):
    linux = tmp_path / "theirs" / "build" / "linux"
    linux.mkdir(parents=True)
    program(linux / "halo", LAUNCHER)
    if with_game:
        program(linux / "opence", GAME)
    ours = program(tmp_path / "chupathingy", OURS)
    return linux, ours


@pytest.mark.parametrize("name", ["halo", "opence"])
def test_launcher_and_game_copied(tmp_path, quick, name):
    linux, ours = build(tmp_path)
    status, result, logs = run(tmp_path, linux / name, ours)
    host = logs / "host-theirs"
    assert (host / "bin" / "halo").is_file() and (host / "bin" / "opence").is_file()
    # (the launcher found its game: the copy ran until the test stopped it)
    assert "opence running" in (host / "out.log").read_text()
    assert not (host / "exit.json").exists()
    direction = result["directions"][0]
    assert "did_not_start" not in direction
    assert direction["steps"]["stability"]["pass"], direction["steps"]["stability"]
    # (no game: the stand-ins play none, so the client never joins)
    assert status == 1
    assert "search found no host" in direction["steps"]["versions"]["detail"]


def test_build_that_does_not_start(tmp_path, quick):
    # (a launcher alone: what the gate did with build-616's halo)
    linux, ours = build(tmp_path, with_game=False)
    status, result, logs = run(tmp_path, linux / "halo", ours)
    assert status == 1
    direction = result["directions"][0]
    versions = direction["steps"]["versions"]
    assert not versions["pass"] and versions.get("did_not_start")
    assert versions["detail"].startswith("host-theirs: the build did not start (exited in ")
    assert versions["detail"].endswith(" s: Expected the opence executable beside halo.)")
    assert "search found no host" not in versions["detail"]
    assert direction["did_not_start"] == versions["detail"]
    exited = json.loads((logs / "host-theirs" / "exit.json").read_text())
    assert exited["status"] == 1 and exited["seconds"] < crossplay_test.EARLY_EXIT
    # (check, reading the run's logs again later, says the same)
    again = tmp_path / "again.json"
    subprocess.run([sys.executable, str(Path(crossplay_test.__file__)), "check", "--work", str(tmp_path / "work"),
        "--out", str(again), "--only", "theirs-host", "--no-baseline"], check=False, capture_output=True)
    assert json.loads(again.read_text())["directions"][0]["did_not_start"] == versions["detail"]


def test_not_started_rules(tmp_path):
    copy = crossplay_test.Copy(str(tmp_path), "copy", None, "theirs", None, None)
    os.makedirs(copy.folder)

    def exited(status, seconds, output):
        (Path(copy.folder) / "exit.json").write_text(json.dumps({"status": status, "seconds": seconds}))
        (Path(copy.folder) / "out.log").write_text(output)
        return copy.not_started()

    assert exited(1, 0.4, "Expected the opence executable beside halo.\n\n") == \
        "the build did not start (exited in 0 s: Expected the opence executable beside halo.)"
    assert exited(127, 2, "") == "the build did not start (exited in 2 s: no output)"
    # (a clean quit, a late exit, or one after the network test ran: it started)
    assert exited(0, 1, "bye\n") is None
    assert exited(1, crossplay_test.EARLY_EXIT + 1, "late\n") is None
    assert exited(1, 1, "network test: joining\nrefused\n") is None
    (Path(copy.folder) / "exit.json").unlink()
    assert copy.not_started() is None
