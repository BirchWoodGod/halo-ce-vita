"""Project Ark's one-line hooks in the shared code (port/linux/include/ark_hooks.h).

- ARK(code) and ARK_ELSE(with_mode, without) each have a twin without
  HALO_ARK: nothing, or the engine's own value;
- every build reads the header (halo_port_limits.h, which each prefix header
  reads, the consoles' too);
- they expand as they should with and without HALO_ARK, and __LINE__ does
  not move;
- every hook in source/ and port/ closes on its own line, so a build without
  the mode compiles each unit line for line as before."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HEADER = ROOT / "port" / "linux" / "include" / "ark_hooks.h"


def test_each_macro_has_its_twin():
    text = HEADER.read_text(encoding="utf-8")
    with_mode, without = text.split("#else", 1)
    for name in ("ARK", "ARK_ELSE"):
        assert re.search(rf"#define {name}\(", with_mode), name
        assert re.search(rf"#define {name}\(", without), name
    assert re.search(r"#define ARK\(\.\.\.\)\s*$", without, re.M)
    assert re.search(r"#define ARK_ELSE\(with_mode, without\) \(without\)\s*$", without, re.M)


def test_every_build_reads_it():
    limits = (ROOT / "port" / "linux" / "include" / "halo_port_limits.h").read_text(encoding="utf-8")
    assert '#include "ark_hooks.h"' in limits


SNIPPET = r"""
#include "ark_hooks.h"
int with_hook(int x) { ARK(x += 100;) return ARK_ELSE(x * 2, x); }
int line_after = __LINE__;
"""


@pytest.mark.parametrize("ark", [False, True])
def test_expansion_and_lines(tmp_path, ark):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    # (the header alone: port/linux/include has stand-ins for the C library's own headers)
    shutil.copy(HEADER, tmp_path / HEADER.name)
    (tmp_path / "snippet.c").write_text(SNIPPET)
    (tmp_path / "main.c").write_text(
        "#include <stdio.h>\nint with_hook(int);\nextern int line_after;\n"
        "int main(void) { printf(\"%d %d\\n\", with_hook(1), line_after); return 0; }\n")
    binary = tmp_path / "run"
    subprocess.run([compiler, "-std=gnu11", f"-I{tmp_path}", *(["-DHALO_ARK"] if ark else []),
                    "-o", str(binary), str(tmp_path / "snippet.c"), str(tmp_path / "main.c")], check=True)
    value, line = subprocess.run([str(binary)], capture_output=True, text=True, check=True).stdout.split()
    assert int(value) == (202 if ark else 1)
    assert int(line) == 4


def hook_lines():
    # (git grep's -E has no \b on every system, macOS's among them: the word
    # boundary is checked here)
    found = subprocess.run(["git", "grep", "-n", "-E", r"ARK(_ELSE)?\(", "--", "source", "port"], cwd=ROOT,
                           capture_output=True, text=True).stdout.splitlines()
    for entry in found:
        path, number, text = entry.split(":", 2)
        if path.endswith("ark_hooks.h") or not re.search(r"\bARK(_ELSE)?\(", text):
            continue
        yield path, number, text


def test_every_hook_closes_on_its_line():
    count = 0
    for path, number, text in hook_lines():
        for match in re.finditer(r"\bARK(_ELSE)?\(", text):
            depth, index = 0, match.end() - 1
            while index < len(text):
                depth += {"(": 1, ")": -1}.get(text[index], 0)
                if depth == 0:
                    break
                index += 1
            assert depth == 0, f"{path}:{number}: a hook that does not close on its line"
            count += 1
    assert count > 0
