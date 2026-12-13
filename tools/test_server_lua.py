"""The dedicated server's SAPP Lua binding (port/linux/game/lua_sapp.c)
against Chalwk's SAPP API definition (SPCLib's reference/apis/sapp/sapp.lua,
MIT, Jericho Crosby; fetched at a fixed commit, skipped without the
network): every function, callback and get_var variable SAPP 10.2.1 has is
bound, or left out with a note in tools/server_lua_fixtures.py's
CHECKLIST_NOTES. Also the fixture runner's reading of a server's log.
Running the scripts themselves is tools/server_lua_fixtures.py's (Linux).
"""
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import server_lua_fixtures as fixtures  # noqa: E402


def test_sapp_api_checklist(tmp_path):
    try:
        fixtures.fetch("spclib", tmp_path)
    except Exception as problem:  # (no network, no git)
        pytest.skip(f"SPCLib could not be fetched: {problem}")
    assert fixtures.checklist(tmp_path) == 0


def test_judge_reads_the_log(tmp_path):
    logs = tmp_path / "data" / "logs"
    logs.mkdir(parents=True)
    (logs / "debug.txt").write_text(
        "x  lua: sapp\\lua\\demo.lua: loading (10 bytes)\n"
        "x  lua: sapp\\lua\\demo.lua: loaded\n"
        "x  lua: demo: sig_scan: 1234 is not one this server answers: 0\n"
        "x  lua: check move PASS\n"
        "x  lua: demo: callbacks called: TICK=30 JOIN=2; errors: 0\n")
    result = fixtures.judge("demo", tmp_path)
    assert result["loaded"] and result["callbacks"] == "TICK=30 JOIN=2"
    assert result["needs"] == ["1234"] and result["verdict"] == "partial"
    assert result["checks"] == ["move PASS"]
