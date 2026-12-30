"""Tests what the setup screen's SPV3 UPDATES row makes of an install of the
release ADD SPV3 installs, held against a newer release's list
(port/common/modes/spv3/host/spv3_updates.c, spv3_installer.c): no count of files, and
the newer release named.

The installer is built as its fuzz target builds it
(tools/tests/host_fuzz/spv3_release): with its own small test release, none
of SPV3's.
"""
import json
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
UPDATES = (ROOT / "port" / "common" / "modes" / "spv3" / "host" / "spv3_updates.c").read_text(encoding="utf-8")
LAUNCHER = (ROOT / "port" / "common" / "ui" / "host" / "launcher.c").read_text(encoding="utf-8")
TARGET = json.loads((ROOT / "tools" / "tests" / "host_fuzz" / "spv3_release" / "target.json").read_text())


def compiler():
    found = shutil.which("cc") or shutil.which("clang")
    if not found:
        pytest.skip("no C compiler")
    return found


def test_a_file_of_the_installed_release_is_known_by_its_size(tmp_path):
    main = tmp_path / "main.c"
    main.write_text(
        '#include <stdio.h>\n#include <stdarg.h>\n#include "spv3_installer.h"\n'
        "void platform_log(const char *format, ...)\n{\n\t(void)format;\n}\n"
        "int main(void)\n{\n"
        '\tprintf("%s\\n", spv3_installer_release_name());\n'
        '\tprintf("%d\\n", spv3_installer_known_size("test.yelo", 3000));\n'
        '\tprintf("%d\\n", spv3_installer_known_size("TEST.YELO", 3000));\n'
        '\tprintf("%d\\n", spv3_installer_known_size("test.yelo", 3001));\n'
        '\tprintf("%d\\n", spv3_installer_known_size("other.yelo", 3000));\n'
        '\tprintf("%d\\n", spv3_installer_known_size("test.yel", 3000));\n'
        '\tprintf("%d\\n", spv3_installer_known_size("test.yelo2", 3000));\n'
        # (a Lua file is not one of SPV3's folder)
        '\tprintf("%d\\n", spv3_installer_known_size("modules/test.lua", 50));\n'
        '\tprintf("%d\\n", spv3_installer_known_size("", 3000));\n'
        '\tprintf("%d\\n", spv3_installer_known_size(NULL, 3000));\n'
        "\treturn 0;\n}\n", encoding="utf-8")
    command = [compiler(), *TARGET["flags"], *[f"-I{ROOT / include}" for include in TARGET["includes"]],
        "-o", str(tmp_path / "test"), str(main), *[str(ROOT / source) for source in TARGET["sources"]]]
    built = subprocess.run(command, capture_output=True, text=True)
    if built.returncode:
        # (the platform files are Linux's: elsewhere the build may not link)
        pytest.skip("the installer doesn't build alone here: " + built.stderr[-400:])
    output = subprocess.run([str(tmp_path / "test")], check=True, capture_output=True, text=True).stdout.split()
    assert output == ["test", "1", "1", "0", "0", "0", "0", "0", "0", "0"]


def test_an_install_of_that_release_shows_no_file_count(tmp_path):
    match = re.search(r"^static void spv3_updates_result\(.*\)\n\{", UPDATES, re.M)
    function = UPDATES[match.start():UPDATES.index("\n}\n", match.end()) + 3]
    main = ("int main(int argc, char **argv)\n{\n\tint index;\n\tfor (index = 1; index + 1 < argc; index += 2)\n\t{\n"
            "\t\tint count = -1, newer = -1;\n"
            "\t\tspv3_updates_result(atoi(argv[index]), atoi(argv[index + 1]), &count, &newer);\n"
            "\t\tprintf(\"%d,%d\\n\", count, newer);\n\t}\n\treturn 0;\n}\n")
    (tmp_path / "test.c").write_text("#include <stdio.h>\n#include <stdlib.h>\n" + function + main, encoding="utf-8")
    subprocess.run([compiler(), "-std=gnu99", "-Wall", "-Werror", "-o", str(tmp_path / "test"),
        str(tmp_path / "test.c")], check=True)
    # (files that differ, how many of those are the installed release's own)
    cases = {(0, 0): "0,0", (3, 0): "3,0", (37, 24): "0,1", (42, 29): "0,1", (5, 1): "0,1"}
    arguments = [str(value) for case in cases for value in case]
    output = subprocess.run([str(tmp_path / "test"), *arguments], check=True, capture_output=True,
        text=True).stdout.split()
    assert dict(zip(cases, output)) == cases


def test_the_row_names_the_newer_release_before_any_count():
    start = LAUNCHER.index("static void spv3_update_rows(void)")
    body = LAUNCHER[start:LAUNCHER.index("\n}\n", start)]
    done = body[body.index("case SPV3_UPDATES_DONE:"):body.index("case SPV3_UPDATES_OFF:")]
    assert done.index("spv3_updates_newer_release()") < done.index("if (count)")
    assert '"SPV3 %s is out"' in done
    # (a file that differs is asked of the installer both ways it can differ)
    assert UPDATES.count("*installed = spv3_installer_known_size(local") == 2
