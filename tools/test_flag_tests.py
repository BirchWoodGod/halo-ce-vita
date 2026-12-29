"""TEST_FLAG takes a bit number and applies FLAG itself
(source/cseries/cseries.h). TEST_FLAG(mask, FLAG(type)) shifts by 1 << type
and is never true: Halo 2's object loops never saw a device move that way
(port/linux/game/halo2/h2_sound.c, game issue #4393). No C file in source/
or port/ does it now.

    python3 -m pytest tools/test_flag_tests.py
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PATTERN = re.compile(r"\b(TEST_FLAG|SET_FLAG)\s*\([^;]*?,\s*FLAG\s*\(")


def test_no_flag_test_applies_flag_twice():
	found = []
	for folder in ("source", "port"):
		for path in sorted((ROOT / folder).rglob("*.[ch]")):
			for number, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
				if PATTERN.search(line):
					found.append("%s:%d: %s" % (path.relative_to(ROOT).as_posix(), number, line.strip()))
	assert not found, "\n".join(found)
