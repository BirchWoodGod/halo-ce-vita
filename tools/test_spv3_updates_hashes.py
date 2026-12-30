"""Tests the SHA-256 hashes the SPV3 UPDATES row keeps between sessions
(port/common/modes/spv3/host/spv3_updates.c, taken from the source and compiled alone): a
file is not read again while its size and modification time are the ones
its hash was kept with, and is read again when either changed.
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = (ROOT / "port" / "common" / "modes" / "spv3" / "host" / "spv3_updates.c").read_text(encoding="utf-8")

A = "a" * 64
B = "0123456789abcdef" * 4

MAIN = r'''
static struct spv3_hash table[4];

static const char *text(const char *kept)
{
	return kept ? kept : "none";
}

int main(void)
{
	struct spv3_hash hash;
	char line[SPV3_HASH_LINE_SIZE];
	int count = 0;

	/* (kept, found again only as the same file) */
	count = spv3_hash_keep(table, count, 4, "bitmaps.map", 2061280753LL, 1700000000UL, 123UL, HASH_A);
	printf("%d\n", count);
	printf("%s\n", text(spv3_hash_kept(table, count, "bitmaps.map", 2061280753LL, 1700000000UL, 123UL)));
	printf("%s\n", text(spv3_hash_kept(table, count, "bitmaps.map", 2061280754LL, 1700000000UL, 123UL)));
	printf("%s\n", text(spv3_hash_kept(table, count, "bitmaps.map", 2061280753LL, 1700000001UL, 123UL)));
	printf("%s\n", text(spv3_hash_kept(table, count, "bitmaps.map", 2061280753LL, 1700000000UL, 124UL)));
	printf("%s\n", text(spv3_hash_kept(table, count, "sounds.map", 2061280753LL, 1700000000UL, 123UL)));
	/* (the file changed: its line replaced, not added) */
	count = spv3_hash_keep(table, count, 4, "bitmaps.map", 5LL, 1700000009UL, 0UL, HASH_B);
	printf("%d\n", count);
	printf("%s\n", text(spv3_hash_kept(table, count, "bitmaps.map", 5LL, 1700000009UL, 0UL)));
	printf("%s\n", text(spv3_hash_kept(table, count, "bitmaps.map", 2061280753LL, 1700000000UL, 123UL)));
	/* (no more than the table holds; nothing kept under a bad name or hash) */
	count = spv3_hash_keep(table, count, 4, "bink/credits.bik", 1LL, 1UL, 1UL, HASH_A);
	count = spv3_hash_keep(table, count, 4, "sounds.map", 1LL, 1UL, 1UL, HASH_A);
	count = spv3_hash_keep(table, count, 4, "loc.map", 1LL, 1UL, 1UL, HASH_A);
	count = spv3_hash_keep(table, count, 4, "one_more.yelo", 1LL, 1UL, 1UL, HASH_A);
	printf("%d\n", count);
	count = spv3_hash_keep(table, 1, 4, "a name.map", 1LL, 1UL, 1UL, HASH_A);
	count = spv3_hash_keep(table, count, 4, "short.map", 1LL, 1UL, 1UL, "abc");
	printf("%d\n", count);
	/* (a line written is the line read) */
	spv3_hash_line_format(&table[0], line, sizeof(line));
	printf("%d %s", spv3_hash_line_parse(line, &hash), line);
	printf("%s %lld %lu %lu %s\n", hash.sha256, hash.size, hash.seconds, hash.nanoseconds, hash.name);
	/* (lines that aren't one) */
	printf("%d\n", spv3_hash_line_parse("", &hash));
	printf("%d\n", spv3_hash_line_parse("nonsense\n", &hash));
	printf("%d\n", spv3_hash_line_parse(HASH_A " 5 1 2\n", &hash));
	printf("%d\n", spv3_hash_line_parse("abc 5 1 2 bitmaps.map\n", &hash));
	printf("%d\n", spv3_hash_line_parse(HASH_UPPER " 5 1 2 bitmaps.map\n", &hash));
	printf("%d\n", spv3_hash_line_parse(HASH_A " -5 1 2 bitmaps.map\n", &hash));
	printf("%d\n", spv3_hash_line_parse(HASH_A " 5 1 2 bitmaps.map\n", &hash));
	return 0;
}
'''


def piece(pattern, end="\n}\n"):
    match = re.search(pattern, SOURCE, re.M)
    assert match, pattern
    return SOURCE[match.start():SOURCE.index(end, match.end()) + len(end)]


def test_a_hash_is_kept_for_the_file_as_it_was(tmp_path):
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    pieces = [
        "#include <stdio.h>\n#include <string.h>\nenum { SPV3_PATH_SIZE = 160 };\n",
        f'#define HASH_A "{A}"\n#define HASH_B "{B}"\n#define HASH_UPPER "{A.upper()}"\n',
        piece(r"^enum\n\{\n\tSPV3_HASHES_MAXIMUM", "\n};\n"),
        piece(r"^struct spv3_hash\n\{", "\n};\n"),
        piece(r"^static int spv3_hash_line_parse\("),
        piece(r"^static void spv3_hash_line_format\("),
        piece(r"^static const char \*spv3_hash_kept\("),
        piece(r"^static int spv3_hash_keep\("),
        MAIN,
    ]
    (tmp_path / "test.c").write_text("\n".join(pieces), encoding="utf-8")
    # (GCC's -Wall takes a bounded snprintf's cut for a fault; the code cuts on purpose)
    quiet = ["-Wno-format-truncation"] if "Free Software" in subprocess.run([compiler, "--version"],
        capture_output=True, text=True).stdout else []
    subprocess.run([compiler, "-std=gnu99", "-Wall", "-Werror", *quiet, "-o", str(tmp_path / "test"),
        str(tmp_path / "test.c")], check=True)
    output = subprocess.run([str(tmp_path / "test")], check=True, capture_output=True, text=True).stdout.splitlines()
    line = f"{B} 5 1700000009 0 bitmaps.map"
    assert output == [
        "1", A, "none", "none", "none", "none",
        "1", B, "none",
        "4", "1",
        "1 " + line, line,
        "0", "0", "0", "0", "0", "0", "1",
    ]


def test_the_look_asks_for_a_kept_hash_before_reading_a_file():
    body = piece(r"^static int spv3_file_outdated\(")
    assert body.index("spv3_hash_kept(") < body.index("spv3_file_sha256(path, hex)")
    assert "modification_seconds" in body and "modification_nanoseconds" in body
    thread = piece(r"^static int SDLCALL spv3_updates_thread\(")
    assert thread.index("spv3_hashes_load()") < thread.index("spv3_file_outdated(") < thread.index("spv3_hashes_save()")
