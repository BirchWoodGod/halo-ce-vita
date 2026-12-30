"""Tests the safety net's verdicts (tools/safety_net.py): a stage that
could not run is not a pass, and a test that is skipped where it passed on
the base is a failure. Nothing is built or played.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import safety_net  # noqa: E402


def test_all_stages_passed():
    assert safety_net.verdict([True, True, True]) == ("PASS", 0)
    assert safety_net.verdict([]) == ("PASS", 0)


def test_a_failed_stage_fails():
    assert safety_net.verdict([True, False, True]) == ("FAIL", 1)
    # (a failure counts before a stage that could not run)
    assert safety_net.verdict([None, False]) == ("FAIL", 1)


def test_a_stage_that_could_not_run_is_not_a_pass():
    assert safety_net.verdict([True, None, True]) == ("INCOMPLETE", 2)
    assert safety_net.verdict([None]) == ("INCOMPLETE", 2)


def test_tests_all_passed():
    ok, text, detail = safety_net.tests_verdict({"tools/test_a.py::test_x": "passed"}, {}, 1)
    assert ok and text == "1 passed in 1 files" and detail == []


def test_a_new_failure():
    results = {"tools/test_a.py::test_x": "failed", "tools/test_a.py::test_y": "passed"}
    ok, text, detail = safety_net.tests_verdict(results, {"tools/test_a.py::test_x": "passed"}, 1)
    assert not ok and "1 new failures" in text
    assert detail == ["new: tools/test_a.py::test_x (failed, passed on the base)"]


def test_failing_on_the_base_too_is_not_this_change():
    results = {"tools/test_a.py::test_x": "failed"}
    ok, text, detail = safety_net.tests_verdict(results, {"tools/test_a.py::test_x": "failed"}, 1)
    assert ok and "0 new failures, 1 failing on the base too" in text


def test_skipped_where_the_base_passed_is_a_failure():
    results = {"tools/test_a.py::test_x": "skipped", "tools/test_a.py::test_y": "passed"}
    ok, text, detail = safety_net.tests_verdict(results, {"tools/test_a.py::test_x": "passed"}, 1)
    assert not ok and "1 skipped" in text and "1 new failures" in text
    assert detail == ["new: tools/test_a.py::test_x (skipped, passed on the base)"]


def test_skipped_on_both_is_counted_and_passes():
    results = {"tools/test_a.py::test_x": "skipped", "tools/test_a.py::test_y": "passed"}
    ok, text, detail = safety_net.tests_verdict(results, {"tools/test_a.py::test_x": "skipped"}, 1)
    assert ok and text == "1 passed, 1 skipped in 1 files" and detail == []
