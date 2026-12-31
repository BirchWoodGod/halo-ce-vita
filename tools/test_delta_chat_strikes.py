"""The host's chat pauses that grow with repeat spam (#4174):
port/linux/src/delta_chat_strikes.h, through tools/tests/delta_chat_strikes_test.c,
built as the game builds it (gnu89) and as C99."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent


@pytest.mark.parametrize("standard", ["gnu89", "c99"])
def test_strikes(tmp_path, standard):
    compiler = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not compiler:
        pytest.skip("no C compiler")
    binary = tmp_path / "strikes"
    subprocess.run([compiler, f"-std={standard}", "-Wall", "-Werror", "-I", str(ROOT / "port" / "linux" / "src"), "-idirafter", str(ROOT / "port" / "linux" / "include"),
                    str(ROOT / "tools" / "tests" / "delta_chat_strikes_test.c"), "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip() == "ok"
