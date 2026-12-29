"""Tests when SPV3 mode starts again on the bgfx renderer
(port/common/ui/host/launcher.c's spv3_renderer_preferred, taken from the source
and compiled alone): only in SPV3 mode, only from OpenGL, only when the
player never chose a renderer, and once a run. config.toml is never written
for it.
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = (ROOT / "port" / "common" / "ui" / "host" / "launcher.c").read_text(encoding="utf-8")

# (mode, renderer, chosen, tried): starts again
CASES = {
    ("spv3", "gl", 0, 0): 1,
    ("SPV3", "gl", 0, 0): 1,
    # (a renderer the player chose is kept, OpenGL too)
    ("spv3", "gl", 1, 0): 0,
    # (once a run: bgfx that couldn't start leaves OpenGL drawing)
    ("spv3", "gl", 0, 1): 0,
    # (on a bgfx renderer already)
    ("spv3", "bgfx", 0, 0): 0,
    ("spv3", "d3d12", 0, 0): 0,
    ("spv3", "d3d11", 1, 0): 0,
    # (no other mode)
    ("", "gl", 0, 0): 0,
    ("stubbs", "gl", 0, 0): 0,
    ("spv3x", "gl", 0, 0): 0,
}


def function(name):
    match = re.search(r"^static int " + name + r"\([^)]*\)\n\{", SOURCE, re.M)
    return SOURCE[match.start():SOURCE.index("\n}\n", match.end()) + 3]


def test_only_an_unchosen_opengl_in_spv3_mode_starts_again(tmp_path):
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    main = ("int main(int argc, char **argv)\n{\n\tint index;\n\tfor (index = 1; index + 3 < argc; index += 4)\n"
            "\t\tprintf(\"%d\\n\", spv3_renderer_preferred(argv[index], argv[index + 1], atoi(argv[index + 2]), "
            "atoi(argv[index + 3])));\n"
            "\tprintf(\"%d\\n\", spv3_renderer_preferred(NULL, \"gl\", 0, 0));\n\treturn 0;\n}\n")
    (tmp_path / "test.c").write_text("#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n"
        "#include <strings.h>\n#define SDL_strcasecmp strcasecmp\n" + function("spv3_renderer_preferred") + main,
        encoding="utf-8")
    subprocess.run([compiler, "-std=gnu99", "-Wall", "-Werror", "-o", str(tmp_path / "test"),
        str(tmp_path / "test.c")], check=True)
    arguments = [str(value) for case in CASES for value in case]
    output = subprocess.run([str(tmp_path / "test"), *arguments], check=True, capture_output=True,
        text=True).stdout.split()
    assert {case: int(result) for case, result in zip(CASES, output)} == CASES
    assert output[-1] == "0"


def test_the_preference_is_for_the_run_and_never_written():
    body = function("spv3_renderer_preference")
    # (the run's environment, as HALO_RENDERER sets it for any run)
    assert 'SDL_setenv_unsafe("HALO_RENDERER", preferred, 1)' in body
    assert "config_write" not in body
    assert 'config_chosen("display.renderer")' in body
    # (both starts ask: the setup screen's Play, and a start that skips it)
    assert SOURCE.count("spv3_renderer_preference()") == 2
