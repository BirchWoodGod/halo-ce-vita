#!/usr/bin/env python3
"""Work done inside an assert that a console build drops.

A console's release-style build (configure.py --console-no-debug-asserts:
the Xbox 360, the original Xbox, the Wii U, the Switch) compiles the debug
decomp's asserts out (source/cseries/cseries.h, HALO_ASSERTS_COMPILED_OUT):
match_assert, match_vassert, match_warn, match_vwarn and every macro made
of them (match_dassert, match_hs_assert...) become `if (0) { (void)(expr); }`.
Their expression is never evaluated there, while the desktop builds
evaluate it. Work put inside one (a file read, an assignment, a count) is
done on the desktop and silently not on the consoles: game_state_read_core
read the core inside one, and core_load did nothing on the 360 (#2750).
Work the game needs goes in match_assert_evaluated / match_vassert_evaluated.

Two scans:

- the default, by text, over the shared code (source, port/linux,
  port/console, port/windows): an assert whose expression assigns, counts
  (++, --) or calls a function that reads, writes, allocates or loads.
  The units that keep their asserts on the consoles (source/memory and
  source/cseries, HALO_CONSOLE_KEEP_ASSERTS) are left out. What it finds
  and isn't in KNOWN below fails (tools/test_assert_side_effects.py, in CI).

      python3 tools/assert_side_effects.py

- --clang BUILD --target TARGET, deeper, for a console build that is
  configured (clang only: the Xbox 360's): every game unit of TARGET is
  compiled once more with -fsyntax-only, the dropped asserts as
  __builtin_assume (HALO_ASSERT_SCAN), and clang's -Wassume names each
  assert whose expression may have side effects, calls to getters
  included. A list to read, not a gate.

      python3 chupathingyce/tools/assert_side_effects.py --clang . --target xbox360
"""

import argparse
import re
import shlex
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FOLDERS = ("source", "port/linux", "port/console", "port/windows")
# (their asserts stay on in a console build: HALO_CONSOLE_KEEP_ASSERTS)
KEPT = ("source/memory/", "source/cseries/")
ASSERT = re.compile(r"\bmatch_(?:assert|vassert|warn|vwarn|dassert|dwarn|hs_assert)\s*\(")
WORK = re.compile(
    r"(?<![=!<>+\-*/%&|^])=(?!=)|\+\+|--|"
    r"\b(?:ReadFile|WriteFile|SetFilePointer|CreateFile\w*|DeleteFile\w*|fopen|fread|fwrite|fclose|"
    r"malloc|calloc|realloc|free|cs?memcpy|cs?memset|cs?strcpy|cs?strncpy|datum_new|\w+_read_in_place|"
    r"\w+_(?:new|load|read|write|request|allocate|create|delete|save)(?:_\w+)?)\s*\(")

# found and looked at: each does nothing a console build needs
KNOWN = {
    # dead code (no callers): its message type is read again where used
    ("source/bungie_net/common/key_agreement.c", "(message_type= GET_MESSAGE_TYPE(*msgptr)) == _message_type_packet"),
    # retail's loop guard: only the debug build stopped a runaway search
    ("source/models/model_animations.c", "++infinite_loop_killer<200"),
    # a test, not a delete: whether a Headhunter skull may go (headhunter.c)
    ("source/items/weapons.c", "headhunter_can_delete_skull(weapon_index)"),
    ("source/objects/objects.c", "headhunter_can_delete_skull(object_index)"),
}


def expression(text, start):
    depth, index = 1, start
    while index < len(text) and depth:
        if text[index] == "(":
            depth += 1
        elif text[index] == ")":
            depth -= 1
        index += 1
    return text[start:index - 1]


def scan_text(root=ROOT):
    """[(file, line, expression)] of asserts that do work"""
    found = []
    files = subprocess.run(["git", "ls-files", "-z", *FOLDERS], cwd=root, capture_output=True, text=True,
                           check=True).stdout.split("\0")
    for name in files:
        if not name.endswith((".c", ".h", ".inl")) or name.startswith(KEPT):
            continue
        text = (root / name).read_text(errors="replace")
        for match in ASSERT.finditer(text):
            line_start = text.rfind("\n", 0, match.start()) + 1
            if text[line_start:match.start()].lstrip().startswith("#"):
                continue
            body = expression(text, match.end())
            # (strings, and a message built with csprintf, aren't the test)
            body = re.sub(r'"(?:\\.|[^"\\])*"', '""', body)
            body = re.sub(r"csprintf\s*\(.*", "", body, flags=re.S)
            if WORK.search(body):
                # the expression is the last argument but a message's
                words = " ".join(body.split())
                found.append((name, text.count("\n", 0, match.start()) + 1, words))
    return found


def unknown(found):
    return [(name, line, words) for name, line, words in found
            if not any(name == known_name and known in words for known_name, known in KNOWN)]


def scan_clang(build, target):
    lines = subprocess.run(["ninja", "-C", str(build), "-t", "commands", target], capture_output=True,
                           text=True, check=True).stdout.splitlines()
    commands = []
    for line in lines:
        words = shlex.split(line.split(" && ")[0])
        if " -c " not in line or not words or "clang" not in Path(words[0]).name:
            continue
        kept, skip = [], False
        for word in words:
            if skip:
                skip = False
            elif word in ("-o", "-MF"):
                skip = True
            elif word not in ("-MMD", "-MD", "-c", "-w") and not word.startswith("-W"):
                kept.append(word)
        commands.append(kept + ["-fsyntax-only", "-Wno-everything", "-Wassume", "-DHALO_ASSERT_SCAN"])
    with ThreadPoolExecutor(8) as pool:
        output = "".join(pool.map(lambda command: subprocess.run(command, cwd=build, capture_output=True,
                                                                 text=True).stderr, commands))
    places = sorted({line.split(": warning")[0] for line in output.splitlines() if "[-Wassume]" in line})
    return len(commands), places


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--clang", type=Path, help="a configured console build's folder (its build.ninja)")
    parser.add_argument("--target", default="xbox360")
    arguments = parser.parse_args()
    if arguments.clang:
        count, places = scan_clang(arguments.clang, arguments.target)
        for place in places:
            print(place)
        print(f"{len(places)} asserts whose expression may have side effects, in {count} units")
        return 0
    found = scan_text()
    new = unknown(found)
    for name, line, words in found:
        print(f"{name}:{line}: {'' if (name, line, words) in new else '(known) '}{words[:160]}")
    print(f"{len(found)} asserts that do work, {len(new)} not looked at")
    return 1 if new else 0


if __name__ == "__main__":
    sys.exit(main())
