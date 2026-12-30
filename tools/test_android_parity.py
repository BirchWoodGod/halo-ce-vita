"""The Android app has what the desktop builds have, or says why not.

The Android app builds the desktop's sources (tools/android64_build.py on
tools/lp64_build.py), so it can fall behind in four places. Each is held
here against a list in the tree, so a difference is one somebody wrote
down, with its reason, and never one nobody noticed:

  units     a source file a desktop build compiles and the app doesn't
            (tools/compile_flags/*.txt, the baselines CI keeps current)
  defines   a -DHALO_* switch a desktop build sets and the app doesn't
            (the same baselines)
  settings  a setting that is the desktop's alone (port_config.c's
            _platform_desktop without _platform_android)
  gates     a preprocessor line that asks HALO_ANDROID or __ANDROID__ in
            the shared code: each may leave the app without something

tools/android_parity.txt lists the units, defines and settings the app goes
without, each with its reason after a #. A new one fails here until it is
in the app's build too or on the list. A line that no longer matches
anything fails too, so the list stays true.

tools/android_gates_reviewed.txt lists every gate (its file, a hash of its
text and what it does for the app). A new or changed gate fails until it is
reviewed:

    python3 tools/test_android_parity.py --write    # adds the new ones as TODO
    (then say what each does: "platform", "same" or "gap: why")

docs/android-parity.md is the list for people.
"""
import fnmatch
import hashlib
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BASELINES = ROOT / "tools" / "compile_flags"
PARITY = ROOT / "tools" / "android_parity.txt"
GATES = ROOT / "tools" / "android_gates_reviewed.txt"
SETTINGS = ROOT / "port" / "linux" / "src" / "port_config.c"

# the desktop builds the app is held against, and the app's own
DESKTOP = ("linux64", "macos", "windows64")
ANDROID = "android64"
# the folders every one of them compiles from (a platform's own folder,
# port/windows or port/macos or port/android, is its own business)
SHARED = ("source/", "port/common/", "port/linux/", "port/third_party/", "generated/")
# where a gate can leave the app without something the desktop has
GATED = ("source", "port/common", "port/linux")
GATE_SUFFIXES = (".c", ".h", ".inl", ".inc", ".cpp")
GATE_LINE = re.compile(r"^\s*#\s*(if|ifdef|ifndef|elif)\b.*\b(HALO_ANDROID|__ANDROID__)\b")
SETTING = re.compile(r'\{\s*"([a-z0-9_.]+)",\s*_config_\w+,[^{}]*?,\s*((?:_platform_\w+\s*\|?\s*)+),', re.S)


def baseline(name):
    """(units, defines) of tools/compile_flags/<name>_cc.txt: the shared
    sources it compiles, spelled alike for every build, and its -DHALO_*"""
    units, defines = set(), set()
    for line in (BASELINES / f"{name}_cc.txt").read_text(encoding="utf-8").splitlines():
        if line.startswith("flags:"):
            defines.update(re.findall(r"-D(HALO_\w+)", line))
        elif " -> " in line:
            source = line.split(" -> ")[0].strip().replace("\\", "/")
            # (a rewritten copy or a generated source: build/<name>/lp64/..., build/<name>/generated/...)
            source = re.sub(r"^build/[^/]+/lp64/", "", source)
            source = re.sub(r"^build/[^/]+/generated/", "generated/", source)
            if source.startswith(SHARED):
                units.add(source)
    return units, defines


def desktop_only_settings():
    """the settings port_config.c marks for the desktop and not for Android"""
    found = set()
    for name, platforms in SETTING.findall(SETTINGS.read_text(encoding="utf-8")):
        marks = set(re.findall(r"_platform_\w+", platforms))
        if "_platform_desktop" in marks and not marks & {"_platform_android", "_platform_all"}:
            found.add(name)
    return found


def exceptions():
    """tools/android_parity.txt: {kind: [(pattern, reason)]}"""
    listed = {"unit": [], "define": [], "setting": []}
    for number, line in enumerate(PARITY.read_text(encoding="utf-8").splitlines(), 1):
        text, _, reason = line.partition("#")
        words = text.split()
        if not words:
            continue
        assert len(words) == 2 and words[0] in listed, f"{PARITY.name}:{number}: unit, define or setting, then a name"
        assert reason.strip(), f"{PARITY.name}:{number}: {words[1]} has no reason after a #"
        listed[words[0]].append((words[1], reason.strip()))
    return listed


def unexplained(kind, missing):
    """the missing names no line of the list covers, and the lines that cover nothing"""
    patterns = [pattern for pattern, _ in exceptions()[kind]]
    left = sorted(name for name in missing if not any(fnmatch.fnmatchcase(name, pattern) for pattern in patterns))
    stale = sorted(pattern for pattern in patterns if not any(fnmatch.fnmatchcase(name, pattern) for name in missing))
    return left, stale


def message(kind, left, stale):
    lines = []
    if left:
        lines.append(f"the desktop builds have these {kind}s and the Android app doesn't: " + ", ".join(left)
                     + f". Give the app each one (tools/android64_build.py, port_config.c's _platform_all), or add "
                     f"a '{kind} <name>  # reason' line to tools/android_parity.txt and a row to docs/android-parity.md")
    if stale:
        lines.append(f"tools/android_parity.txt lists {kind}s the app no longer goes without: " + ", ".join(stale)
                     + ". Remove their lines")
    return "; ".join(lines)


def test_android_builds_the_desktop_units():
    android_units, _ = baseline(ANDROID)
    missing = set()
    for name in DESKTOP:
        missing |= baseline(name)[0] - android_units
    left, stale = unexplained("unit", missing)
    assert not left and not stale, message("unit", left, stale)


def test_android_sets_the_desktop_defines():
    _, android_defines = baseline(ANDROID)
    missing = set()
    for name in DESKTOP:
        missing |= baseline(name)[1] - android_defines
    left, stale = unexplained("define", missing)
    assert not left and not stale, message("define", left, stale)


def test_android_has_the_desktop_settings():
    left, stale = unexplained("setting", desktop_only_settings())
    assert not left and not stale, message("setting", left, stale)


def gates():
    """{(file, hash): how many} of the gates in the shared code: a file's
    gates of the same text (#ifdef HALO_ANDROID) are one entry, counted"""
    found = {}
    for folder in GATED:
        for path in sorted((ROOT / folder).rglob("*")):
            relative = path.relative_to(ROOT).as_posix()
            if path.suffix not in GATE_SUFFIXES or "/third_party/" in relative or "/tests/" in relative:
                continue
            # (a condition over several lines, each ended with a backslash, is one line)
            for line in path.read_text(encoding="utf-8", errors="replace").replace("\\\n", " ").splitlines():
                if GATE_LINE.match(line):
                    text = " ".join(line.split())
                    key = (relative, hashlib.sha1(text.encode("utf-8")).hexdigest()[:16])
                    found[key] = found.get(key, 0) + 1
    return found


def reviewed():
    """{(file, hash): (how many, note)} of tools/android_gates_reviewed.txt"""
    notes = {}
    for line in GATES.read_text(encoding="utf-8").splitlines():
        if line and not line.startswith("#"):
            entry, _, note = line.partition("#")
            name, digest, count = entry.split()
            notes[(name, digest)] = (int(count), note.strip())
    return notes


def test_every_android_gate_reviewed():
    notes = reviewed()
    new = sorted({key[0] for key, count in gates().items() if key not in notes or count > notes[key][0]})
    todo = sorted({name for (name, _), (_, note) in notes.items() if not note or note.startswith("TODO")})
    assert not new, (
        "preprocessor lines that ask HALO_ANDROID or __ANDROID__, not reviewed yet (does each leave the Android "
        "app without something the desktop has?): " + ", ".join(new)
        + ". Run python3 tools/test_android_parity.py --write, then say what each new line does")
    assert not todo, "tools/android_gates_reviewed.txt: lines still marked TODO in " + ", ".join(todo)
    for (name, _), (_, note) in notes.items():
        assert note.split(":")[0] in ("platform", "same", "gap"), (
            f"tools/android_gates_reviewed.txt: {name}: a note is 'platform', 'same' or 'gap: why', not '{note}'")


HEADER = """\
# tools/test_android_parity.py: the preprocessor lines that ask HALO_ANDROID or __ANDROID__ in the shared code
# (source, port/common, port/linux), each reviewed: its file, a hash of its text, how many times the file has it, and what they do for the app.
#   platform   Android's way of doing the same job (its storage, its input, OpenGL ES, bionic)
#   same       nothing a player sees (a section name, a log line, a test tool)
#   gap: why   the app goes without something the desktop has; docs/android-parity.md has it
"""

if __name__ == "__main__" and "--write" in sys.argv:
    notes = reviewed() if GATES.is_file() else {}
    lines = []
    for (name, digest), count in sorted(gates().items()):
        note = notes.get((name, digest), (0, ""))[1]
        lines.append(f"{name} {digest} {count}  # {note or 'TODO'}")
    GATES.write_text(HEADER + "\n".join(lines) + "\n", encoding="utf-8")
    print(f"{len(lines)} gates listed, {sum(line.endswith('# TODO') for line in lines)} to review")
