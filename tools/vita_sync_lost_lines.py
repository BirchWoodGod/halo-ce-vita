#!/usr/bin/env python3
"""Lines the Vita's engine layer added that a sync with Chupathingy's main lost.

    python3 tools/vita_sync_lost_lines.py --base <fork base> --vita <Vita engine before the sync> --main <main merged> [--head <sync head>]

Every line the Vita's engine added since its fork base (BASE..VITA, its own commits and its merges' resolutions), read
in the sync head's file of the same name (followed through main's renames, BASE..MAIN), is:
  - kept: in the head's file;
  - main's: missing, and main's own history since BASE added or removed that line (main took it in, then reworded,
    moved or dropped it: main's choice, with the commit that touched it as the evidence);
  - MISSING: neither - the Vita's own change, lost in the merge.
Exit 1 when a line is MISSING (each listed by file, with the Vita commit that added it), 0 otherwise. The Vita's own
layer (LAYER_FILES: the setup page, the maker, the sender, their tests and docs; LAYER_LINES: the make's Vita hunks) is
never main's to drop: its missing lines are MISSING whatever main's history did. Lines under 25
characters (braces, short returns) and files that are not C sources or headers are not read. --ignore FILE lists
paths (one a line, # comments) whose missing lines were reviewed and are explained elsewhere, and single reviewed lines
("line: TEXT", the line's text as it was).

The rule this checks: a merge never takes a file whole from main where the Vita's layer touches it.
"""
import argparse
import collections
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCES = (".c", ".h", ".inc")
# The Vita's own layer, whatever main does with it: the setup page, the maker and the sender live in warthog-vita (main
# reverted them, chupathingyce #4625). A line of these files the head lacks is MISSING even where main's history removed
# it - a sync never takes main's deletion of the Vita's layer. Read whatever their kind (tests, docs too).
LAYER_FILES = re.compile(r"(^|/)(vita_wizard[^/]*|h3_vita_maps[^/]*|made_delta[^/]*|made_bind[^/]*|vita_maps_send[^/]*|"
                         r"h3_sound_pack[^/]*|pack_record\.h|posix_process[^/]*|win32_process[^/]*|macos_vita_wizard[^/]*|"
                         r"test_vita_wizard\.py|test_vita_maps_maker\.py|test_made_delta\.py|test_made_bind\.py|"
                         r"vita-setup\.md|vita-maker-tests\.yml)$")
# ... and the Vita's hunks in the make's shared files: their lines that name the Vita
LAYER_LINES = (re.compile(r"(^|/)(h3_level\.[ch]|h3_level_[^/]*\.inc|h2_level\.[ch]|h3_sandbox\.c|h3_cache\.c)$"),
               re.compile(r"vita", re.I))


def layer(path, text):
    """whether a line of a file is the Vita's own layer (LAYER_FILES, LAYER_LINES)"""
    return bool(LAYER_FILES.search(path)) or (bool(LAYER_LINES[0].search(path)) and bool(LAYER_LINES[1].search(text)))


def git(repo, *args):
    return subprocess.run(["git", "-C", repo, *args], capture_output=True, text=True, errors="replace").stdout


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--engine", default=os.path.join(ROOT, "chupathingyce"), help="the engine's repository (the submodule)")
    parser.add_argument("--base", required=True, help="the Vita engine's fork base with main (git merge-base VITA MAIN)")
    parser.add_argument("--vita", required=True, help="the Vita engine as it was before the sync")
    parser.add_argument("--main", required=True, help="the main merged into the sync")
    parser.add_argument("--head", default="HEAD", help="the sync's head (default: the engine's HEAD)")
    parser.add_argument("--ignore", help="a file of paths whose missing lines are explained")
    parser.add_argument("--all", action="store_true", help="list main's lines too, not only the MISSING ones")
    args = parser.parse_args()
    repo = args.engine
    ignored, ignored_lines = set(), set()
    if args.ignore:
        for line in open(args.ignore, encoding="utf-8"):
            # ("line: TEXT" - one reviewed line, wherever it is, the rest of the line its text; else a path, # its note)
            if line.startswith("line: "):
                ignored_lines.add(line[6:].strip())
                continue
            line = line.split("#", 1)[0].strip()
            if line:
                ignored.add(line)

    renamed = {}
    for line in git(repo, "diff", "-M", "--name-status", args.base, args.main).splitlines():
        parts = line.split("\t")
        if parts[0].startswith("R"):
            renamed[parts[1]] = parts[2]

    files = [f for f in git(repo, "diff", "--name-only", "--diff-filter=AM", args.base, args.vita).splitlines()
             if f.endswith(SOURCES) or LAYER_FILES.search(f)]
    missing_total = main_total = kept_total = 0
    report = []
    for path in files:
        if path in ignored:
            continue
        added = []
        for line in git(repo, "diff", "-U0", args.base, args.vita, "--", path).splitlines():
            if line.startswith("+") and not line.startswith("+++"):
                text = line[1:].strip()
                if len(text) > 24:
                    added.append(text)
        if not added:
            continue
        head_path = renamed.get(path, path)
        have = set(x.strip() for x in git(repo, "show", f"{args.head}:{head_path}").splitlines())
        lost = [text for text in added if text not in have and text not in ignored_lines]
        kept_total += len(added) - len(lost)
        if not lost:
            continue
        # main's own history of the file since the base: every line it added or removed, with the commit
        touched = {}
        commit = None
        for line in git(repo, "log", "-p", "--format=@@commit %h %s", f"{args.base}..{args.main}", "--",
                        path, head_path).splitlines():
            if line.startswith("@@commit "):
                commit = line[9:]
            elif (line.startswith("+") or line.startswith("-")) and not line.startswith(("+++", "---")):
                touched.setdefault(line[1:].strip(), commit)
        # the Vita commit that added each lost line
        vita_commit = {}
        commit = None
        for line in git(repo, "log", "-p", "--reverse", "--format=@@commit %h %s", f"{args.base}..{args.vita}", "--",
                        path).splitlines():
            if line.startswith("@@commit "):
                commit = line[9:]
            elif line.startswith("+") and not line.startswith("+++"):
                vita_commit.setdefault(line[1:].strip(), commit)
        mains = [(text, touched[text]) for text in lost if text in touched and not layer(path, text)]
        missing = [(text, vita_commit.get(text, "?")) for text in lost if text not in touched or layer(path, text)]
        main_total += len(mains)
        missing_total += len(missing)
        report.append((len(missing), path, head_path, missing, mains))

    for count, path, head_path, missing, mains in sorted(report, key=lambda r: (-r[0], r[1])):
        if not missing and not args.all:
            continue
        print(f"{path}" + (f" -> {head_path}" if head_path != path else "") + f": {len(missing)} MISSING, {len(mains)} main's")
        by_commit = collections.OrderedDict()
        for text, commit in missing:
            by_commit.setdefault(commit, []).append(text)
        for commit, texts in by_commit.items():
            print(f"    MISSING (the Vita's {commit[:80]}):")
            for text in texts:
                print(f"        {text[:150]}")
        if args.all:
            for text, commit in mains:
                print(f"    main's ({commit[:60]}): {text[:110]}")
    print(f"the Vita's added lines: {kept_total} kept, {main_total} main's (taken in, then changed by main), "
          f"{missing_total} MISSING")
    return 1 if missing_total else 0


if __name__ == "__main__":
    sys.exit(main())
