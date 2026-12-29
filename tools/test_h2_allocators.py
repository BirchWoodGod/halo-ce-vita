"""Halo 2 and 3 mode (port/linux/game/halo2/): memory freed by the allocator
that made it, checked in each unit as the compiler sees it.

Which allocator malloc, calloc, realloc, free and strdup mean changes inside
a unit: cseries.h sends malloc, realloc and free to the game's debug
allocator (debug_malloc, debug_free), while calloc and strdup stay the C
library's; h2_heap.h (the 64-bit builds, ahead of each unit) sends all of
them to Halo 2's heap (h2_heap_*); a unit may #undef them again. The game's
free halts on a block it never handed out, so a unit that frees with it
must never make blocks with calloc or strdup, the C library's or the heap's
(the bug fixed in h2_vehicle_damage.c, #3867), and a unit that makes blocks
with the game's malloc or realloc must not free with the C library's free.

The check runs the build's own compile commands (ninja -t commands, from a
configured build.ninja) with -E, so the macros are exactly the build's, and
reads the calls that remain. Without a configured build with Halo 2's units,
or without ninja and a compiler, it is skipped, unless
HALO_H2_ALLOCATORS_REQUIRED=1 (CI's Halo 2 server job, after its build:
.github/workflows/pr.yml), where that fails instead.

    python3 -m pytest tools/test_h2_allocators.py
"""
import re
import shlex
import shutil
import subprocess
from pathlib import Path

import os

import pytest

REQUIRED = os.environ.get("HALO_H2_ALLOCATORS_REQUIRED") == "1"
ROOT = Path(__file__).resolve().parent.parent
# (the build's targets whose units are checked, HALO_H2_ALLOCATORS_TARGETS,
# space-separated: CI's server job builds server-x64 alone; none, the
# build's default targets)
TARGETS = os.environ.get("HALO_H2_ALLOCATORS_TARGETS", "").split()
UNITS = re.compile(r"(?:^|/)port/linux/game/halo2/[\w.-]+\.c$")


def unit_commands():
	if not (ROOT / "build.ninja").is_file() or not shutil.which("ninja"):
		return []
	try:
		out = subprocess.run(["ninja", "-C", str(ROOT), "-t", "commands", *TARGETS], capture_output=True, text=True,
			timeout=120).stdout
	except (OSError, subprocess.SubprocessError):
		return []
	found = {}
	for line in out.splitlines():
		try:
			words = shlex.split(line)
		except ValueError:
			continue
		if "-c" not in words or "-o" not in words:
			continue
		source = words[words.index("-c") + 1]
		if not UNITS.search(source):
			continue
		obj = words[words.index("-o") + 1]
		found.setdefault(Path(source).name + " (" + obj.split("/obj/")[0] + ")", words)
	return sorted(found.items())


COMMANDS = unit_commands()


def preprocessed(words):
	words = list(words)
	# (a compiler launcher's prefix - CI's ccache -: the compiler alone)
	while words and Path(words[0]).name in ("ccache", "sccache"):
		words = words[1:]
	for flag in ("-MMD", "-MD"):
		while flag in words:
			words.remove(flag)
	while "-MF" in words:
		k = words.index("-MF")
		del words[k:k + 2]
	k = words.index("-o")
	del words[k:k + 2]
	words[words.index("-c")] = "-E"
	words += ["-w", "-P"]
	result = subprocess.run(words, cwd=str(ROOT), capture_output=True, text=True, timeout=300)
	if result.returncode != 0:
		message = "the unit does not preprocess here: " + result.stderr.strip()[:400]
		if REQUIRED:
			pytest.fail(message)
		pytest.skip(message)
	return result.stdout


def calls(text, name):
	"""the calls of name (not its declarations: those end in a type's words before it)"""
	count = 0
	for m in re.finditer(r"(?<![\w.>])%s\s*\(" % name, text):
		before = text[max(0, m.start() - 40):m.start()]
		if re.search(r"(\bvoid|\bchar|\bint|\*|\b__attribute__\(\(.*\)\))\s*$", before):
			continue
		count += 1
	return count


def test_units_found():
	if REQUIRED:
		assert COMMANDS, "no configured build with Halo 2's units (build.ninja and ninja)"


@pytest.mark.skipif(not COMMANDS, reason="no configured build with Halo 2's units (build.ninja and ninja)")
@pytest.mark.parametrize("name,words", COMMANDS, ids=[c[0] for c in COMMANDS] or None)
def test_one_allocator(name, words):
	text = preprocessed(words)
	game_free = calls(text, "debug_free")
	game_made = calls(text, "debug_malloc") + calls(text, "debug_realloc")
	if game_free:
		for other in ("calloc", "strdup", "strndup", "h2_heap_malloc", "h2_heap_calloc", "h2_heap_realloc", "h2_heap_strdup"):
			assert not calls(text, other), "%s: %s, freed by the game's free" % (name, other)
	if game_made:
		assert not calls(text, "free"), "%s: the game's malloc, freed by the C library's free" % name
