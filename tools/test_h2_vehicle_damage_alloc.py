"""Halo 2's vehicle damage definitions (port/linux/game/halo2/h2_vehicle_damage.c,
and Ark's copy): made and freed by one allocator. The file frees them with
free, which cseries.h sends to the game's debug allocator, so they must be
made with its malloc: calloc is the C library's, and the game's free halts
on a block it never handed out.

    python3 -m pytest tools/test_h2_vehicle_damage_alloc.py
"""
import re
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
FILES = [
	ROOT / "port" / "linux" / "game" / "halo2" / "h2_vehicle_damage.c",
	ROOT / "port" / "linux" / "game" / "ark" / "h2_vehicle_damage.c",
]


def code(path):
	text = path.read_text(encoding="utf-8")
	text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
	return re.sub(r"//[^\n]*", "", text)


@pytest.mark.parametrize("path", FILES, ids=lambda p: p.parent.name)
def test_one_allocator(path):
	if not path.exists():
		pytest.skip("no such file")
	text = code(path)
	assert '#include "cseries.h"' in text
	assert re.search(r"\bfree\s*\(", text)
	for name in ("calloc", "strdup", "strndup"):
		assert not re.search(r"\b%s\s*\(" % name, text), name
