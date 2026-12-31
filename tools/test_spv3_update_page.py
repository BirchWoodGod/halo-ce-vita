"""Tests which page SPV3's news may send the UPDATES row to
(port/common/modes/spv3/host/spv3_updates.c's spv3_update_page_allowed, taken from the
source and compiled alone): a page of SPV3's own repository, nothing else.
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = (ROOT / "port" / "common" / "modes" / "spv3" / "host" / "spv3_updates.c").read_text(encoding="utf-8")

ALLOWED = [
    "https://github.com/Masterz1337/SPV3.4",
    "https://github.com/Masterz1337/SPV3.4/releases",
    "https://github.com/Masterz1337/SPV3.4/releases/latest",
    "https://github.com/Masterz1337/SPV3.4/releases/tag/v3.4.1",
]
REFUSED = [
    "",
    "http://github.com/Masterz1337/SPV3.4/releases",
    "https://example.com/Masterz1337/SPV3.4/releases",
    "https://github.com/Masterz1337/SPV3.4.example.com/",
    "https://github.com/Masterz1337/SPV3.45/releases",
    "https://github.com/Masterz1337/SPV3.4@example.com/",
    "https://github.com/Masterz1337/SPV3.4/../../other/repository",
    "https://github.com/Masterz1337/SPV3.4/%2e%2e/other",
    "https://github.com/Masterz1337/SPV3.4/releases latest",
    "https://github.com/Someone/SPV3.4/releases",
    "file:///etc/hosts",
]


def test_only_a_page_of_spv3s_repository_is_opened(tmp_path):
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    defines = "\n".join(re.findall(r"^#define SPV3_UPDATES_(?:REPOSITORY|DEFAULT_PAGE) .*$", SOURCE, re.M))
    match = re.search(r"^static int spv3_update_page_allowed\(const char \*page\)\n\{", SOURCE, re.M)
    function = SOURCE[match.start():SOURCE.index("\n}\n", match.end()) + 3]
    main = ("int main(int argc, char **argv)\n{\n\tint index;\n\tfor (index = 1; index < argc; index++)\n"
            "\t\tprintf(\"%d\\n\", spv3_update_page_allowed(argv[index]));\n"
            "\tprintf(\"%d\\n\", spv3_update_page_allowed(SPV3_UPDATES_DEFAULT_PAGE));\n\treturn 0;\n}\n")
    (tmp_path / "test.c").write_text("#include <stdio.h>\n#include <string.h>\n" + defines + "\n" + function + main,
        encoding="utf-8")
    subprocess.run([compiler, "-std=gnu99", "-Wall", "-Werror", "-o", str(tmp_path / "test"), str(tmp_path / "test.c")],
        check=True)
    pages = ALLOWED + REFUSED
    output = subprocess.run([str(tmp_path / "test"), *pages], check=True, capture_output=True, text=True).stdout.split()
    results = dict(zip(pages, output))
    assert [page for page in ALLOWED if results[page] != "1"] == []
    assert [page for page in REFUSED if results[page] != "0"] == []
    # (the page opened when news.json's is refused is one of them)
    assert output[-1] == "1"
