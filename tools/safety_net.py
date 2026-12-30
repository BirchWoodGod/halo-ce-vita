#!/usr/bin/env python3
"""The safety net: one command that shows a cleanup changed nothing it
shouldn't (#1771: dead code taken out, loaders made one, settings merged,
text changed, files moved).

It builds two commits, the base (by default where HEAD left origin/main) and
the head (HEAD), and holds the head against the base:

  tests          the tools/test_*.py suites CI doesn't run (CI's are named in
                 .github/actions/linux-tests); a test that fails on the base
                 too is listed apart, as not this change's
  determinism    a game recorded with the base (tools/test_determinism.py:
                 the scripted bot on Blood Gulch) replayed with the head:
                 every tick's hashes the same
  draw hashes    b30's start and a10's first fight (tools/draw_hash.py),
                 OpenGL and bgfx: every tick the base draws the same twice,
                 the head must draw as it did
  campaign       a real a10 start (it compiles and runs the level's scripts,
                 #2013) to the player's control, and Blood Gulch loaded:
                 no halt, EXCEPTION, crash or FAILED line the base didn't have
  content        tools/content_hashes.py over a few Xbox, Custom Edition and
                 MCC maps, where they are on this machine
  flags          every compile's command line from ninja -t commands, for
                 each target configure.py wrote: the same flags, paths aside
                 (a file moved to another folder can change how it compiles),
                 each changed unit named with its module (tools/modules.txt)

and prints one PASS or FAIL with what differed. Exit status 0 on PASS, 1 on
FAIL. A stage that could not run here (no maps, say) and was not left out
with --skip or --only makes the verdict INCOMPLETE, exit status 2: nothing
failed, but not everything asked for was checked.

    HALO_DATA_ROOT_SCRIPT=~/halo-maps/new-data-root.sh python3 tools/safety_net.py
    python3 tools/safety_net.py --base origin/main --head my-branch --maps-mcc <MCC>/halo1/maps
    python3 tools/safety_net.py --skip draw --skip tests      # the quick parts only

The two commits are built in a clone of their own (--work, build/safety-net by
default: git clone --shared, so this checkout is only read, and only
committed work is in the head), one after the other in the same folder so
the second build compiles only what changed. What a commit gave (its build,
its test results, its recorded games and draw hashes) is kept under --work
by its hash, so a second run against the same base plays only the head.
Every copy of the game runs off the network with its own home, save and data
folders (a data root of links, made by the script HALO_DATA_ROOT_SCRIPT
names: maps are never copied), one at a time. Needs a macOS or Linux build
machine (Linux: --xvfb for the games); documented in docs/ci.md.
"""

import argparse
import hashlib
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

STAGES = ("tests", "determinism", "draw", "campaign", "content", "flags")
TITLES = {"tests": "tests", "determinism": "determinism", "draw": "draw hashes", "campaign": "campaign start",
          "content": "content hashes", "flags": "compile flags"}

# the views the draw hashes take: a map and the tick its game stops at (b30's
# start repeats on every tick; a10 by tick 1500 has the player in the corridor
# after the opening, as renderer_gate_views.txt has it)
DRAW_VIEWS = (("b30", 300), ("a10", 1500))
CAMPAIGN_START = ("a10", 1500)
LOAD_VIEW = ("bloodgulch", 150)
DETERMINISM_MAP = "bloodgulch"
DETERMINISM_TICKS = 450

# the maps the content hashes read, where they are: (kind, folder in the data
# root or --maps-mcc, file)
CONTENT_MAPS = (
    ("Xbox", "maps", "bloodgulch.map"),
    ("Xbox", "maps", "a10.map"),
    ("CE", "maps_ce", "favela_gulch.map"),  # (Ogg Vorbis sounds in the map)
    ("CE", "maps_ce", "sneak.map"),
    ("MCC", "mcc", "bloodgulch.map"),
    ("MCC", "mcc", "custom_edition/sounds.map"),
)

# lines in a game's log that mean it went wrong
# (in capitals as the game writes them; "0 failed" in the shaders' line is fine)
BAD_LINE = re.compile(r"EXCEPTION|\bhalt(ed)?\b|\bFAILED\b|\bcrash:|Assertion failed|[Ss]egmentation fault|"
                      r"\b[1-9]\d* failed\b")
HASH_LINE = re.compile(r"(draw|rd) hash: ")

# the build targets whose compiles are compared (those configure.py wrote)
FLAG_TARGETS = ("macos", "linux", "linux64", "server", "windows", "windows64", "android64", "freebsd64")
PATH_OPTIONS = ("-I", "-iquote", "-isystem", "-idirafter", "-include", "-MF", "-MT", "-MQ", "-o", "-c",
                "--sysroot", "-isysroot", "-L", "-F", "-fprofile-use", "-fprofile-instr-use")


def say(text):
    print(f"safety net: {text}", flush=True)


def git(*arguments, cwd=ROOT):
    return subprocess.run(["git", "-C", str(cwd), *arguments], check=True, capture_output=True,
                          text=True).stdout.strip()


def minutes(seconds):
    seconds = int(seconds)
    return f"{seconds // 60}m{seconds % 60:02d}s" if seconds >= 60 else f"{seconds}s"


# ---------- the two commits' builds, in a clone of their own

class Commits:
    """The clone both commits are checked out and built in, one at a time,
    and what each gave, kept by commit under work/<sha>/"""

    def __init__(self, work, xvfb):
        self.work = work
        self.tree = work / "tree"
        self.xvfb = xvfb
        self.at = None
        # (configure.py's extra arguments for a commit's build: --head-configure)
        self.extra = {}
        if platform.system() == "Darwin":
            self.target, self.built = "macos", Path("build/macos/chupathingy")
        else:
            self.target, self.built = "linux64", Path("build/linux64/chupathingy")

    def kept(self, sha):
        # (a build with extra arguments keeps what it gave apart, by its own name)
        extra = self.extra.get(sha, [])
        folder = self.work / (sha + "".join("+" + argument.lstrip("-").replace("/", "_") for argument in extra))
        folder.mkdir(parents=True, exist_ok=True)
        return folder

    def checkout(self, sha):
        if self.at == sha:
            return
        if not (self.tree / ".git").exists():
            say(f"cloning this checkout into {self.tree}")
            subprocess.run(["git", "clone", "-q", "--shared", "--no-checkout", str(ROOT), str(self.tree)], check=True)
        # (the clone shares this checkout's objects: any commit here is there)
        if self.tree.resolve() == ROOT.resolve():
            raise SystemExit("safety net: the work folder's clone is this checkout")
        git("checkout", "-q", "--detach", "--force", sha, cwd=self.tree)
        if git("rev-parse", "HEAD", cwd=self.tree) != sha:
            raise SystemExit(f"safety net: the clone isn't at {sha}")
        self.at = sha

    def configure(self, sha):
        self.checkout(sha)
        log = self.kept(sha) / "configure.log"
        with open(log, "w") as output:
            result = subprocess.run([sys.executable, "configure.py", *self.extra.get(sha, [])], cwd=self.tree, stdout=output,
                                    stderr=subprocess.STDOUT)
        if result.returncode:
            raise RuntimeError(f"configure.py failed (see {log})")

    def binary(self, sha):
        """The commit's game, built once: its path"""
        kept = self.kept(sha) / "chupathingy"
        if kept.exists():
            return kept
        self.configure(sha)
        log = self.kept(sha) / "build.log"
        say(f"building {sha[:9]} (ninja {self.target})")
        with open(log, "w") as output:
            result = subprocess.run(["ninja", self.target], cwd=self.tree, stdout=output, stderr=subprocess.STDOUT)
        if result.returncode:
            raise RuntimeError(f"{sha[:9]} didn't build (see {log})")
        shutil.copy2(self.tree / self.built, kept)
        return kept

    def commands(self, sha):
        """Every target's commands as ninja would run them: {target: text}"""
        kept = self.kept(sha) / "commands.json"
        if kept.exists():
            return json.loads(kept.read_text())
        self.configure(sha)
        listed = subprocess.run(["ninja", "-t", "targets", "depth", "1"], cwd=self.tree, capture_output=True,
                                text=True, check=True).stdout
        present = {line.split(":")[0] for line in listed.splitlines() if line.endswith(": phony")}
        found = {}
        for target in FLAG_TARGETS:
            if target in present:
                found[target] = subprocess.run(["ninja", "-t", "commands", target], cwd=self.tree,
                                               capture_output=True, text=True, check=True).stdout
        kept.write_text(json.dumps(found))
        return found


# ---------- 1. the test suites CI doesn't run

def ci_tests():
    """The test files CI's test step names (and the settings script it runs)"""
    text = (ROOT / ".github" / "actions" / "linux-tests" / "action.yml").read_text()
    return set(re.findall(r"tools/(test_\w+\.py)", text))


def test_files(tree):
    skip = ci_tests() | {"test_determinism.py"}  # (stage 2 plays it, base against head)
    files = sorted(f"tools/{path.name}" for path in (tree / "tools").glob("test_*.py") if path.name not in skip)
    return files


def base_test_files(sha):
    """test_files for a commit, from its tree (no checkout)"""
    skip = ci_tests() | {"test_determinism.py"}
    names = git("ls-tree", "--name-only", sha, "tools/").splitlines()
    return sorted(name for name in names if re.fullmatch(r"tools/test_\w+\.py", name) and name[6:] not in skip)


def run_tests(commits, sha, files, scratch):
    """{test: outcome} for these files at this commit (outcomes kept by commit)"""
    kept_path = commits.kept(sha) / "tests.json"
    kept = json.loads(kept_path.read_text()) if kept_path.exists() else {"files": [], "results": {}}
    wanted = [name for name in files if name not in kept["files"]]
    commits.checkout(sha)
    present = [name for name in wanted if (commits.tree / name).exists()]
    if present:
        report = scratch / f"tests-{sha[:9]}.xml"
        home = scratch / "tests-home"
        home.mkdir(parents=True, exist_ok=True)
        import site

        # (a home of their own; Python's user packages, pytest's say, still found)
        environment = dict(os.environ, HOME=str(home), TMPDIR=str(scratch), PYTHONDONTWRITEBYTECODE="1",
                           PYTHONUSERBASE=os.environ.get("PYTHONUSERBASE", site.getuserbase()))
        say(f"tests at {sha[:9]}: {len(present)} files")
        subprocess.run([sys.executable, "-m", "pytest", "-q", "-p", "no:cacheprovider",
                        "--continue-on-collection-errors", f"--junitxml={report}",
                        f"--basetemp={scratch / ('pytest-' + sha[:9])}", *present],
                       cwd=commits.tree, env=environment, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if not report.exists():
            raise RuntimeError(f"pytest wrote no report at {sha[:9]}")
        kept["results"].update(junit(report.read_text()))
        report.unlink()
    kept["files"] = sorted(set(kept["files"]) | set(wanted))
    kept_path.write_text(json.dumps(kept))
    return {name: outcome for name, outcome in kept["results"].items()
            if any(name == file or name.startswith(file.rstrip("/") + "/") or name.startswith(file + "::")
                   for file in files)}


def junit(text):
    """{tools/test_x.py::test_y: passed, failed, error or skipped} from pytest's
    junit report"""
    import xml.etree.ElementTree as ElementTree

    results = {}
    for case in ElementTree.fromstring(text).iter("testcase"):
        classname, name = case.get("classname", ""), case.get("name", "")
        if classname:
            parts = classname.split(".")
            # (a test class's name stays after the module's)
            module = [part for part in parts if not part[:1].isupper()]
            classes = [part for part in parts if part[:1].isupper()]
            test = "/".join(module) + ".py::" + "::".join(classes + [name])
        else:
            # (a file that didn't import: its name as a module)
            test = name.replace(".", "/") + ".py"
        outcome = "passed"
        for child in case:
            if child.tag in ("failure", "error", "skipped"):
                outcome = {"failure": "failed"}.get(child.tag, child.tag)
        results[test] = outcome
    return results


def tests_verdict(results, before, file_count):
    """(ok, text, detail) for the head's outcomes held against the base's
    (before: the outcomes on the base of the files that have a failed or
    skipped test on the head). New: a test that fails and didn't on the
    base, and one that is skipped and passed on the base (it checks nothing
    now)"""
    broken = sorted(name for name, outcome in results.items() if outcome in ("failed", "error"))
    skipped = sorted(name for name, outcome in results.items() if outcome == "skipped")
    passed = sum(1 for outcome in results.values() if outcome == "passed")
    new = [name for name in broken if before.get(name) not in ("failed", "error")]
    old = [name for name in broken if name not in new]
    unskipped = [name for name in skipped if before.get(name) == "passed"]
    skips = f", {len(skipped)} skipped" if skipped else ""
    detail = [f"new: {name} ({results[name]}" + (", not on the base)" if name not in before else ", passed on the base)")
              for name in new]
    detail += [f"new: {name} (skipped, passed on the base)" for name in unskipped]
    if old:
        detail.append(f"failing on the base too (not this change): {len(old)}: "
                      + ", ".join(shorten(old, 8)))
    if not broken and not unskipped:
        return True, f"{passed} passed{skips} in {file_count} files", detail
    text = f"{passed} passed{skips}, {len(new) + len(unskipped)} new failures, {len(old)} failing on the base too"
    return not new and not unskipped, text, detail


def stage_tests(run):
    commits, base, head = run.commits, run.base, run.head
    commits.checkout(head)
    files = test_files(commits.tree)
    results = run_tests(commits, head, files, run.scratch)
    # (the base runs only the files with a test that failed or was skipped
    # on the head)
    unsure = sorted({name.split("::")[0] for name, outcome in results.items() if outcome != "passed"})
    owners = [file for file in files if any(name == file or name.startswith(file) for name in unsure)]
    before = run_tests(commits, base, owners, run.scratch) if owners else {}
    ok, text, detail = tests_verdict(results, before, len(files))
    # (a test file the base has and the head doesn't is named, not failed: a
    # cleanup may take a test out with what it tested)
    gone = sorted(set(base_test_files(base)) - set(files))
    if gone:
        detail.append(f"on the base and not here: {len(gone)}: " + ", ".join(shorten(gone, 8)))
    return ok, text, detail


def shorten(names, most):
    return names[:most] + ([f"and {len(names) - most} more"] if len(names) > most else [])


# ---------- 2. determinism: the base's game replayed by the head

def stage_determinism(run):
    sys.path.insert(0, str(ROOT / "tools"))
    import test_determinism as determinism

    maps = run.xbox_maps()
    if not (maps / f"{DETERMINISM_MAP}.map").exists():
        return None, f"no {DETERMINISM_MAP}.map in the data root's maps: skipped", []
    base_bin, head_bin = run.commits.binary(run.base), run.commits.binary(run.head)
    kept = run.commits.kept(run.base) / f"determinism-{DETERMINISM_MAP}-{DETERMINISM_TICKS}"
    inputs, recorded = kept / "inputs.bin", kept / "hashes.txt"
    work = run.scratch / "determinism"
    if not recorded.exists():
        kept.mkdir(parents=True, exist_ok=True)
        path = determinism.play(str(base_bin), str(maps), str(work), "record", "record", str(inputs),
                                DETERMINISM_MAP, DETERMINISM_TICKS, determinism.DEFAULT_SEED)
        shutil.copyfile(path, recorded)
    golden = determinism.read_hashes(str(recorded))
    replay = determinism.play(str(head_bin), str(maps), str(work), "replay", "replay", str(inputs),
                              DETERMINISM_MAP, len(golden[0]), determinism.DEFAULT_SEED)
    problems = determinism.compare("base", golden, "head", determinism.read_hashes(replay))
    shutil.rmtree(work, ignore_errors=True)
    if not problems:
        return True, f"{DETERMINISM_MAP}, {len(golden[0])} ticks: the head plays the base's game the same", []
    # (does the base play its own game the same? if not, the check proves nothing)
    again = determinism.play(str(base_bin), str(maps), str(work), "base-replay", "replay", str(inputs),
                             DETERMINISM_MAP, len(golden[0]), determinism.DEFAULT_SEED)
    itself = determinism.compare("base", golden, "base again", determinism.read_hashes(again))
    shutil.rmtree(work, ignore_errors=True)
    if itself:
        return False, "the base doesn't replay its own game the same either: no verdict", problems + itself
    return False, f"{DETERMINISM_MAP}: the head plays differently", problems


# ---------- 3 and 4. the games the draw hashes and the campaign start play

class Games:
    """Fixed-step games (tools/draw_hash.py's play) of one build on one map
    to a tick: their draw hash lines and their logs' bad lines. The base's
    are kept by commit; each is played once a run."""

    def __init__(self, run):
        sys.path.insert(0, str(ROOT / "tools"))
        import draw_hash
        import renderer_gate

        self.draw_hash, self.gate, self.run = draw_hash, renderer_gate, run
        self.played = {}

    def play(self, sha, renderer, game_map, tick, label="a"):
        """{frames, bad, renderer_seen} or {failed: reason}"""
        key = (sha, renderer, game_map, tick, label)
        if key in self.played:
            return self.played[key]
        kept = self.run.commits.kept(sha) / "games" / f"{renderer}-{game_map}-{tick}-{label}.json"
        if sha == self.run.base and kept.exists():
            self.played[key] = json.loads(kept.read_text())
            return self.played[key]
        binary = self.run.commits.binary(sha)
        out = self.run.scratch / "games" / f"{sha[:9]}-{renderer}"
        out.mkdir(parents=True, exist_ok=True)
        arguments = argparse.Namespace(out=out, tick=tick, frozen=30, still=6, timeout=300.0, size="1280x720",
                                       keep=True, maps_ce=None, maps_mcc=None, xvfb=self.run.commits.xvfb)
        name = f"{label}-{self.gate.safe(game_map)}"
        result = {}
        try:
            say(f"{'base' if sha == self.run.base else 'head'} {sha[:9]}: {game_map} to tick {tick} on {renderer}")
            result["frames"] = self.draw_hash.play(self.gate, binary, game_map, label, {}, arguments, renderer)
        except (RuntimeError, OSError, ValueError, subprocess.CalledProcessError) as reason:
            result["failed"] = str(reason)
        text = ""
        logs = [out / f"{name}.log"] + sorted((out / "scratch" / name).rglob("*.txt"))
        for path in logs:
            if path.is_file():
                text += path.read_text(errors="replace")
        result["bad"] = sorted({line.strip() for line in text.splitlines()
                                if BAD_LINE.search(line) and not HASH_LINE.search(line)})
        result["renderer_seen"] = f"renderer={renderer}" in text
        shutil.rmtree(out / "scratch" / name, ignore_errors=True)
        if sha == self.run.base and "failed" not in result:
            kept.parent.mkdir(parents=True, exist_ok=True)
            kept.write_text(json.dumps(result))
        self.played[key] = result
        return result


def stage_draw(run):
    games = run.games()
    draw_hash = games.draw_hash
    ok, lines, detail = True, [], []
    for renderer in run.renderers:
        for game_map, tick in DRAW_VIEWS:
            where = f"{renderer} {game_map}"
            first = games.play(run.base, renderer, game_map, tick, "a1")
            second = games.play(run.base, renderer, game_map, tick, "a")
            head = games.play(run.head, renderer, game_map, tick, "b")
            failed = [f"{who}: {result['failed']}" for who, result in
                      (("base", first), ("base", second), ("head", head)) if "failed" in result]
            if failed:
                ok = False
                detail += [f"{where}: {reason}" for reason in failed]
                lines.append(f"{where} didn't play")
                continue
            if not head["renderer_seen"]:
                ok = False
                detail.append(f"{where}: the head didn't draw with {renderer}")
            twice = draw_hash.compare_ticks(first["frames"], second["frames"])
            unrepeatable = {t for name, ticks in twice.items() if name != "same" for t in ticks}
            against = draw_hash.without(draw_hash.compare_ticks(second["frames"], head["frames"]), unrepeatable)
            frozen = draw_hash.verdict(draw_hash.settled(second["frames"], 6), draw_hash.settled(head["frames"], 6))
            frozen_twice = draw_hash.verdict(draw_hash.settled(first["frames"], 6),
                                             draw_hash.settled(second["frames"], 6))
            different = against.get("different", [])
            if different or not against or (frozen_twice == "same" and frozen in ("different", "no hash")):
                ok = False
                detail.append(f"{where}: {draw_hash.summary(against)}; frozen tick {frozen}"
                              + (f"; different on ticks {draw_hash.ranges(different)}" if different else ""))
            lines.append(f"{where} {len(against.get('same', []))}/{tick}")
            if unrepeatable:
                detail.append(f"{where}: {len(unrepeatable)} ticks left out (the base draws them differently twice)")
    return ok, "ticks the same: " + ", ".join(lines), detail


def same_line(line):
    return re.sub(r"0x[0-9a-fA-F]+|\d+(\.\d+)?", "#", line)


def stage_campaign(run):
    games = run.games()
    ok, detail, played = True, [], []
    renderer = run.renderers[0]
    for game_map, tick in (CAMPAIGN_START, LOAD_VIEW):
        # (the draw hashes' games, when they played it)
        label = "b" if (game_map, tick) in DRAW_VIEWS and "draw" in run.stages else "a"
        head = games.play(run.head, renderer, game_map, tick, label)
        base = games.play(run.base, renderer, game_map, tick, "a")
        if "failed" in head:
            ok = False
            detail.append(f"{game_map}: the head didn't reach tick {tick}: {head['failed']}")
            continue
        # (numbers aside: times and addresses change from run to run)
        before = {same_line(line) for line in base.get("bad", []) if BAD_LINE.search(line)}
        bad = [line for line in head["bad"] if BAD_LINE.search(line)]
        new = sorted(line for line in bad if same_line(line) not in before)
        if new:
            ok = False
            detail += [f"{game_map}: new line: {line}" for line in shorten(new, 10)]
        if bad and not new:
            detail.append(f"{game_map}: {len(bad)} lines the base has too (not this change)")
        played.append(f"{game_map} to tick {tick}")
    return ok, (", ".join(played) or "nothing played") + (" with no new halt/EXCEPTION/FAILED lines" if ok else ""), \
        detail


# ---------- 5. content hashes

def stage_content(run):
    data = run.data_root()
    files, missing = [], []
    for kind, folder, name in CONTENT_MAPS:
        root = Path(run.maps_mcc).expanduser() if folder == "mcc" and run.maps_mcc else (
            None if folder == "mcc" else data / folder)
        path = root / name if root else None
        if path and path.is_file():
            files.append((kind, str(path.resolve())))
        else:
            missing.append(f"{kind} {name}" + (" (no --maps-mcc)" if folder == "mcc" and not run.maps_mcc else ""))
    if not files:
        return None, "no maps found: skipped", missing
    paths = [path for _, path in files]
    digest = hashlib.sha256("\n".join(paths).encode()).hexdigest()[:12]
    lists = {}
    for sha in (run.head, run.base):
        kept = run.commits.kept(sha) / f"content-{digest}.txt"
        if not kept.exists() or sha == run.head:
            run.commits.checkout(sha)
            tool = run.commits.tree / "tools" / "content_hashes.py"
            if not tool.exists():
                return None, f"no tools/content_hashes.py at {sha[:9]}: skipped", []
            temporary = run.scratch / "content-tmp"
            temporary.mkdir(parents=True, exist_ok=True)
            result = subprocess.run([sys.executable, str(tool), "--out", str(kept), *paths], cwd=run.commits.tree,
                                    env=dict(os.environ, TMPDIR=str(temporary)), capture_output=True, text=True)
            shutil.rmtree(temporary, ignore_errors=True)
            if result.returncode:
                return False, f"content_hashes.py failed at {sha[:9]}", result.stdout.splitlines()[-5:] + \
                    result.stderr.splitlines()[-5:]
        lists[sha] = kept.read_text().splitlines()
    before, after = lists[run.base], lists[run.head]
    kinds = {}
    for kind, _ in files:
        kinds[kind] = kinds.get(kind, 0) + 1
    counted = ", ".join(f"{kind} {count}" for kind, count in kinds.items())
    notes = [f"not on this machine: {', '.join(missing)}"] if missing else []
    if before == after:
        return True, f"{len(files)} maps ({counted}), {len(after)} lines the same", notes
    differ = [f"- {a}\n      + {b}" for a, b in zip(before, after) if a != b]
    if len(before) != len(after):
        differ.append(f"{len(before)} lines on the base, {len(after)} on the head")
    return False, f"{len(differ)} lines differ ({counted})", shorten(differ, 10) + notes


# ---------- 6. compile flags

def compiles(text):
    """{source's name: [normalized command]} for a target's compiles"""
    found = {}
    for line in text.splitlines():
        words = line.split()
        if "-c" not in words or "-o" not in words:
            continue
        source = words[words.index("-c") + 1] if words.index("-c") + 1 < len(words) else ""
        if not source or source.startswith("-"):
            sources = [word for word in words if re.search(r"\.(c|cc|cpp|cxx|m|mm|S|s)$", word)]
            source = sources[-1] if sources else ""
        if not source:
            continue
        flags, includes = normalize(words, source)
        found.setdefault(os.path.basename(source), []).append((flags, includes))
    return found


def normalize(words, source):
    """The command's flags with its paths taken out (each path kept by its
    last folder or file name), and its include folders apart"""
    flags, includes = [], []
    skip = False
    for index, word in enumerate(words):
        if skip:
            skip = False
            continue
        if word == source:
            flags.append("<source>")
            continue
        if word.startswith("-DHALO_COMMIT="):
            # (each commit's own: the build's identity)
            flags.append("-DHALO_COMMIT=<commit>")
            continue
        if word in ("-o", "-MF", "-MT", "-MQ"):
            flags.append(word + " <out>")
            skip = True
            continue
        if word in ("-I", "-iquote", "-isystem", "-idirafter") and index + 1 < len(words):
            includes.append(f"{word} {short(words[index + 1])}")
            skip = True
            continue
        joined = next((option for option in ("-I", "-isystem") if word.startswith(option) and len(word) > len(option)),
                      None)
        if joined:
            includes.append(f"{joined} {short(word[len(joined):])}")
            continue
        if word in ("-include",) and index + 1 < len(words):
            flags.append(f"-include {short(words[index + 1])}")
            skip = True
            continue
        flags.append(short(word) if "/" in word and not word.startswith("-D") else word)
    return " ".join(flags), includes


def short(path):
    """a path as its last part (a moved file keeps its name)"""
    if "=" in path and path.startswith("-"):
        option, _, value = path.partition("=")
        return f"{option}={short(value)}"
    return os.path.basename(path.rstrip("/")) or path


def modules_by_name(tree):
    """{a source's file name: its modules} from a tree's module manifest
    (tools/modules.txt), to say which module a changed unit is in; {} for a
    commit from before the manifest"""
    manifest = Path(tree) / "tools" / "modules.txt"
    found = {}
    if manifest.is_file():
        for line in manifest.read_text(encoding="utf-8").splitlines():
            words = line.split("#", 1)[0].split()
            if len(words) >= 3:
                found.setdefault(os.path.basename(words[0].replace("%20", " ")), set()).add(words[1])
    return found


def stage_flags(run):
    before, after = run.commits.commands(run.base), run.commits.commands(run.head)
    # (the head's manifest: each changed unit's module)
    run.commits.checkout(run.head)
    modules = modules_by_name(run.commits.tree)

    def module_of(name):
        return f" [{', '.join(sorted(modules[name]))}]" if name in modules else ""
    ok, detail, counted = True, [], []
    include_notes = 0
    for target in sorted(set(before) | set(after)):
        if target not in before or target not in after:
            detail.append(f"{target}: only on the {'head' if target in after else 'base'}")
            continue
        one, two = compiles(before[target]), compiles(after[target])
        counted.append(f"{target} {sum(len(v) for v in two.values())}")
        gone = sorted(set(one) - set(two))
        added = sorted(set(two) - set(one))
        if gone:
            detail.append(f"{target}: no longer compiled: {', '.join(shorten(gone, 10))}")
        if added:
            detail.append(f"{target}: newly compiled: {', '.join(shorten(added, 10))}")
        changed, include_changed = [], []
        for name in sorted(set(one) & set(two)):
            flags_one = sorted(flags for flags, _ in one[name])
            flags_two = sorted(flags for flags, _ in two[name])
            if flags_one != flags_two:
                changed.append((name, flags_one, flags_two))
            elif sorted(map(sorted, (i for _, i in one[name]))) != sorted(map(sorted, (i for _, i in two[name]))):
                include_changed.append(name)
        for name, flags_one, flags_two in changed[:10]:
            a, b = set(" ".join(flags_one).split()), set(" ".join(flags_two).split())
            detail.append(f"{target}: {name}{module_of(name)}: flags differ: base only {' '.join(sorted(a - b)) or '-'}; "
                          f"head only {' '.join(sorted(b - a)) or '-'}")
        if len(changed) > 10:
            detail.append(f"{target}: and {len(changed) - 10} more files whose flags differ")
        if changed:
            ok = False
        if include_changed:
            include_notes += len(include_changed)
            detail.append(f"{target}: include folders differ (not a failure) for {len(include_changed)} files: "
                          + ", ".join(shorten(include_changed, 6)))
    text = "compiles: " + ", ".join(counted) + (": the same flags, paths aside" if ok else "")
    return ok, text, detail


# ---------- the run

class Run:
    def __init__(self, arguments):
        self.arguments = arguments
        self.work = Path(arguments.work).expanduser().resolve()
        self.scratch = self.work / "scratch"
        self.commits = Commits(self.work, arguments.xvfb)
        self.renderers = arguments.renderer or ["gl", "bgfx"]
        self.maps_mcc = arguments.maps_mcc or os.environ.get("HALO_MAPS_MCC")
        self.stages = [stage for stage in (arguments.only or STAGES) if stage not in arguments.skip]
        self._data = None
        self._games = None
        self.base = self.head = None

    def data_root(self):
        if self._data is None:
            script = os.environ.get("HALO_DATA_ROOT_SCRIPT")
            if not script or not Path(script).expanduser().exists():
                raise RuntimeError("set HALO_DATA_ROOT_SCRIPT to the script that makes a data root of links "
                                   "to your maps")
            folder = self.scratch / "data"
            subprocess.run(["bash", str(Path(script).expanduser()), str(folder)], check=True,
                           stdout=subprocess.DEVNULL)
            self._data = folder
        return self._data

    def xbox_maps(self):
        return (self.data_root() / "maps").resolve()

    def games(self):
        if self._games is None:
            self.data_root()  # (renderer_gate needs the script: checked here first)
            self._games = Games(self)
        return self._games


def resolve(arguments):
    head = git("rev-parse", "--verify", f"{arguments.head}^{{commit}}")
    if arguments.base:
        base = git("rev-parse", "--verify", f"{arguments.base}^{{commit}}")
    else:
        base = git("merge-base", "origin/main", head)
    return base, head


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--base", help="the commit before the change (default: where HEAD left origin/main)")
    parser.add_argument("--head", default="HEAD", help="the commit with the change (default: HEAD)")
    parser.add_argument("--work", default=str(ROOT / "build" / "safety-net"),
                        help="the clone, the builds and what each commit gave (a GB or two; build/safety-net)")
    parser.add_argument("--skip", action="append", default=[], choices=STAGES, help="leave out a stage")
    parser.add_argument("--only", action="append", choices=STAGES, help="run only this stage (more than once: these)")
    parser.add_argument("--renderer", action="append", choices=("gl", "bgfx"),
                        help="the draw hashes' renderers (default: both; --renderer gl is quicker)")
    parser.add_argument("--maps-mcc", help="MCC's halo1/maps folder, for the content hashes (or HALO_MAPS_MCC)")
    parser.add_argument("--head-configure", action="append", default=[], metavar="ARGUMENT",
                        help="an argument configure.py builds the head with (--head-configure=--halo2: Halo 1 "
                             "unchanged in a build with Halo 2 mode)")
    parser.add_argument("--xvfb", help="Linux: an Xvfb display for the games (:96)")
    parser.add_argument("--port-base", type=int, default=0, metavar="N",
                        help="the games' ports moved to N on (HALO_TEST_PORT_BASE; 0: 5150), so runs on other "
                        "bases go side by side")
    parser.add_argument("--keep", action="store_true", help="keep the scratch folder (the games' logs)")
    parser.add_argument("--forget", action="store_true", help="throw away what earlier runs kept, and the clone")
    arguments = parser.parse_args()
    if arguments.port_base:
        # (read by test_determinism.py and renderer_gate.py, imported below)
        os.environ["HALO_TEST_PORT_BASE"] = str(arguments.port_base)

    run = Run(arguments)
    # (a --work folder is only ever one this tool made: it holds the marker,
    # so --forget and the scratch clean-up never delete anything else)
    marker = run.work / ".safety-net"
    if run.work.exists() and any(run.work.iterdir()) and not marker.exists():
        raise SystemExit(f"safety net: {run.work} isn't a folder this tool made; pick an empty or new --work")
    if arguments.forget and marker.exists():
        shutil.rmtree(run.work)
    run.work.mkdir(parents=True, exist_ok=True)
    marker.touch()
    try:
        run.base, run.head = resolve(arguments)
    except subprocess.CalledProcessError as error:
        raise SystemExit(f"safety net: {error.stderr.strip() or error}")
    if arguments.head_configure:
        run.commits.extra[run.head] = list(arguments.head_configure)
    if run.base == run.head:
        raise SystemExit(f"safety net: the base and the head are the same commit ({run.head[:9]})")
    started = time.time()
    shutil.rmtree(run.scratch, ignore_errors=True)
    run.scratch.mkdir(parents=True)
    say(f"base {run.base[:9]}{'' if arguments.base else ' (where HEAD left origin/main)'}, head {run.head[:9]}")
    if arguments.head == "HEAD" and git("status", "--porcelain", "--untracked-files=no"):
        say("note: this checkout has changes not committed; only commits are checked")

    functions = {"tests": stage_tests, "determinism": stage_determinism, "draw": stage_draw,
                 "campaign": stage_campaign, "content": stage_content, "flags": stage_flags}
    results = []
    try:
        # (both builds first: a commit that doesn't build fails everything after)
        if any(stage in run.stages for stage in ("determinism", "draw", "campaign")):
            for sha in (run.head, run.base):
                run.commits.binary(sha)
        for stage in run.stages:
            began = time.time()
            try:
                ok, text, detail = functions[stage](run)
            except (RuntimeError, OSError, subprocess.CalledProcessError) as reason:
                ok, text, detail = False, f"couldn't run: {reason}", []
            results.append((stage, ok, text, detail, time.time() - began))
            say(f"{TITLES[stage]}: {'PASS' if ok else 'skipped' if ok is None else 'FAIL'} ({minutes(time.time() - began)})")
    except RuntimeError as reason:
        results.append(("build", False, str(reason), [], 0))
    finally:
        if not arguments.keep:
            shutil.rmtree(run.scratch, ignore_errors=True)

    failed = [result for result in results if result[1] is False]
    word, status = verdict([result[1] for result in results])
    print()
    print(f"Safety net: base {run.base[:9]}, head {run.head[:9]}")
    for stage, ok, text, detail, took in results:
        verdict = "PASS" if ok else "SKIP" if ok is None else "FAIL"
        print(f"  {verdict}  {TITLES.get(stage, stage):<15} {text}  [{minutes(took)}]")
        for line in detail:
            print(f"          {line}")
    for stage in STAGES:
        if stage not in run.stages:
            print(f"  SKIP  {TITLES[stage]:<15} left out (--skip/--only)")
    unrun = [result for result in results if result[1] is None]
    print(word + (f" ({len(failed)} of {len(results)} failed)" if failed else
                  f" ({len(unrun)} of {len(results)} could not run here)" if unrun else "")
          + f" in {minutes(time.time() - started)}")
    return status


def verdict(outcomes):
    """(the word printed, the exit status) for the stages' outcomes: True
    for one that passed, False for one that failed, None for one that could
    not run here (a stage left out with --skip or --only is not among them)"""
    if any(outcome is False for outcome in outcomes):
        return "FAIL", 1
    if any(outcome is None for outcome in outcomes):
        return "INCOMPLETE", 2
    return "PASS", 0


if __name__ == "__main__":
    sys.exit(main())
