"""Tests a profile's service record file (port/linux/src/service_record.c)
through port/linux/tests/service_record_test.c: a record saved and read
back, a file cut short or damaged moved aside (so the games after it are
counted again), and a whole record a stopped save left beside it taken back.
"""
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCES = [ROOT / "port" / "linux" / "tests" / "service_record_test.c", ROOT / "port" / "linux" / "src" / "service_record.c"]


def compiler():
    for name in ("clang", "cc", "gcc"):
        path = shutil.which(name)
        if path:
            return path
    return None


def test_service_record_file(tmp_path):
    if sys.platform == "win32":
        pytest.skip("the harness stands in for the POSIX file calls")
    cc = compiler()
    if not cc:
        pytest.skip("no C compiler")
    harness = tmp_path / "service_record_test"
    subprocess.run([cc, "-std=gnu99", "-Wall", "-Wextra", "-Werror", "-O1", "-g", "-o", str(harness), *map(str, SOURCES)],
        check=True)
    folder = tmp_path / "profile"
    folder.mkdir()
    result = subprocess.run([str(harness), str(folder)], capture_output=True, text=True, timeout=60)
    print(result.stdout)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "FAIL" not in result.stdout
