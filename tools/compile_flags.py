#!/usr/bin/env python3
"""Every unit's compile flags, held against a baseline in the tree.

The builds' compile flags come from configure.py (tools/*_build.py). This
writes build.ninja the way CI does, reads every compile in it (each rule whose
command takes $cflags) and holds what each unit is compiled with against
tools/compile_flags/<rule>.txt. A change in how any unit compiles -- a flag
added, dropped or reordered, a unit no longer built or newly built, a unit
moved to another folder -- fails the check, and the folder's files, uploaded
by CI, show it.

    python3 tools/compile_flags.py check        # configure, then compare (CI)
    python3 tools/compile_flags.py update       # configure, then write the baseline
    python3 tools/compile_flags.py check --no-configure     # this build.ninja as it is

A change that means to change flags updates the baseline in the same pull
request: `update` on each system whose targets changed (Linux: linux,
linux64, the servers and Android; macOS: macos; Windows: windows,
windows64, server-windows64), or the files CI uploaded when the check
failed (docs/ci.md).

Each system only checks its own targets, since a target's flags depend on
the system that configures it (where the SDKs are). Configured with
--portable --pgo=off --lto=off (no -march=native, no profile, no LTO), and
the 32-bit Linux build once more with --ark (Project Ark's units), as
"linux-ark". The compiler is kept by its ninja variable ($linux_cc), so its
path and version are not compared; neither are the commit and the version
the build records, nor where the checkout, Homebrew, the NDK or the home
folder are.
"""

import argparse
import os
import platform
import re
import subprocess
import sys
from pathlib import Path
from typing import Dict, List, Optional, Tuple

ROOT = Path(__file__).resolve().parent.parent
BASELINE_DIR = ROOT / "tools" / "compile_flags"
OUT_DIR = ROOT / "build" / "compile-flags"
CONFIGURE_ARGS = ["--portable", "--pgo=off", "--lto=off"]
# (the configurations: a name, configure.py's extra arguments, and the rules
# kept from it, under a name of their own; None keeps every rule as it is)
CONFIGURATIONS: List[Tuple[str, List[str], Optional[Dict[str, str]]]] = [
    ("default", [], None),
    ("ark", ["--ark"], {"linux_cc": "linux-ark_cc"}),
]
SOURCE_SUFFIXES = (".c", ".cc", ".cpp", ".cxx", ".m", ".mm", ".S", ".s")


def system() -> str:
    if os.environ.get("COMPILE_FLAGS_SYSTEM"):
        # (to read another system's targets from a build.ninja: tests only)
        return os.environ["COMPILE_FLAGS_SYSTEM"]
    name = platform.system()
    return {"Darwin": "macos", "Windows": "windows", "FreeBSD": "freebsd"}.get(name, "linux")


def owner(rule: str) -> str:
    """the system that configures a rule's target"""
    if rule.startswith("macos"):
        return "macos"
    if rule.startswith(("windows", "server-windows", "server_windows")):
        return "windows"
    if rule.startswith("freebsd"):
        return "freebsd"
    return "linux"


# ---------- build.ninja

def _logical_lines(text: str) -> List[str]:
    """build.ninja's lines with ninja_syntax's wrapped lines (a trailing $)
    joined"""
    lines, current = [], ""
    for raw in text.split("\n"):
        line = raw.rstrip("\r")
        if current:
            line = line.lstrip(" ")
        # (a line ending in an odd run of $ is continued)
        trailing = len(line) - len(line.rstrip("$"))
        if trailing % 2 == 1:
            current += line[:-1]
            continue
        lines.append(current + line)
        current = ""
    if current:
        lines.append(current)
    return lines


def _split_paths(text: str) -> List[str]:
    """a build line's paths, unescaped ($ , $:, $$)"""
    paths, word, index = [], "", 0
    while index < len(text):
        char = text[index]
        if char == "$" and index + 1 < len(text):
            word += text[index + 1]
            index += 2
            continue
        if char == " ":
            if word:
                paths.append(word)
            word = ""
        else:
            word += char
        index += 1
    if word:
        paths.append(word)
    return paths


def _unescape(text: str) -> str:
    return re.sub(r"\$(.)", r"\1", text)


def _split_build(rest: str) -> Tuple[List[str], str, List[str]]:
    """'outputs: rule inputs | implicit || order' -> outputs, rule, explicit inputs"""
    # (the first unescaped colon)
    index = 0
    while index < len(rest):
        if rest[index] == "$":
            index += 2
            continue
        if rest[index] == ":":
            break
        index += 1
    outputs = _split_paths(rest[:index].split(" | ")[0])
    words = _split_paths(rest[index + 1:])
    rule = words[0] if words else ""
    explicit = []
    for word in words[1:]:
        if word in ("|", "||", "|@"):
            break
        explicit.append(word)
    return outputs, rule, explicit


def compiles(text: str) -> Dict[str, List[Tuple[str, str, str]]]:
    """{rule: [(input, output, cflags)]} for every compile (a rule whose
    command takes $cflags) in build.ninja's text"""
    rules: Dict[str, str] = {}
    edges: List[Tuple[str, str, List[str], Dict[str, str]]] = []
    current: Optional[Dict[str, str]] = None
    rule_name: Optional[str] = None
    for line in _logical_lines(text):
        if not line or line.lstrip().startswith("#"):
            continue
        if line.startswith("rule "):
            name = line[5:].strip()
            current = {}
            rules[name] = ""
            rule_name = name
            continue
        if line.startswith("build "):
            outputs, rule, explicit = _split_build(line[6:])
            current = {}
            edges.append((outputs[0] if outputs else "", rule, explicit, current))
            rule_name = None
            continue
        if line.startswith("  ") and current is not None and "=" in line:
            key, _, value = line.strip().partition("=")
            current[key.strip()] = value.strip()
            if rule_name is not None and key.strip() == "command":
                rules[rule_name] = value.strip()
            continue
        current = None
        rule_name = None
    found: Dict[str, List[Tuple[str, str, str]]] = {}
    for output, rule, explicit, variables in edges:
        if "$cflags" not in rules.get(rule, "") or "cflags" not in variables:
            continue
        sources = [path for path in explicit if path.endswith(SOURCE_SUFFIXES)]
        if len(sources) != 1:
            continue
        found.setdefault(rule, []).append((sources[0], output, variables["cflags"]))
    return found


def rule_commands(text: str) -> Dict[str, str]:
    commands, name = {}, None
    for line in _logical_lines(text):
        if line.startswith("rule "):
            name = line[5:].strip()
        elif name and line.startswith("  command ="):
            commands[name] = line.partition("=")[2].strip()
            name = None
        elif not line.startswith("  "):
            name = None
    return commands


# ---------- what is compared

def _normalize_path(text: str) -> str:
    # (the checkout, as either separator spells it)
    for root in dict.fromkeys([ROOT.as_posix(), str(ROOT)]):
        for separator in ("/", "\\"):
            text = text.replace(root + separator, "")
        text = text.replace(root, ".")
    home = Path.home().as_posix()
    # (where the SDKs and packages are on this machine)
    text = re.sub(r"/[^\s\"']*/ndk/[^/\s\"']+", "<ndk>", text)
    text = re.sub(r"/opt/homebrew|/usr/local/Homebrew|/usr/local/opt", "<homebrew>", text)
    if home and home != "/":
        text = text.replace(home, "~")
    return text


VOLATILE = re.compile(r'(-DHALO_(?:COMMIT|VERSION)=)(\\?"?)[^\s\\"]*(\\?"?)')


def normalize(cflags: str) -> str:
    flags = _unescape(cflags)
    flags = VOLATILE.sub(r"\1\2<v>\3", flags)
    return " ".join(_normalize_path(flags).split())


def render(rule: str, command: str, units: List[Tuple[str, str, str]]) -> str:
    """a rule's baseline text: each distinct set of flags, then the units
    compiled with it (input -> output)"""
    grouped: Dict[str, List[str]] = {}
    for source, output, cflags in units:
        grouped.setdefault(normalize(cflags), []).append(f"{_normalize_path(source)} -> {_normalize_path(output)}")
    lines = [f"# {rule}: {_normalize_path(command)}",
             f"# {len(units)} units, {len(grouped)} sets of flags (tools/compile_flags.py)", ""]
    for flags in sorted(grouped):
        lines.append(f"flags: {flags}")
        lines.extend(f"  {unit}" for unit in sorted(grouped[flags]))
        lines.append("")
    return "\n".join(lines)


def per_unit(text: str) -> Dict[str, str]:
    """{unit line: its flags} from a baseline text"""
    units, flags = {}, ""
    for line in text.splitlines():
        if line.startswith("flags: "):
            flags = line[len("flags: "):]
        elif line.startswith("  "):
            units[line.strip()] = flags
    return units


# (why a configuration left a target out: build.ninja's comments that say a
# build is left out, and configure.py's lines that say so)
WHY_LEFT_OUT = re.compile(r"(build: no |build: the |build: cannot |disabled)", re.IGNORECASE)
left_out_reasons: List[str] = []


def _note_left_out(output: str, text: str) -> None:
    for line in [*output.splitlines(), *(line[2:] for line in text.splitlines() if line.startswith("# "))]:
        line = line.strip()
        if WHY_LEFT_OUT.search(line) and line not in left_out_reasons:
            left_out_reasons.append(line)


def configure(extra: List[str]) -> str:
    command = [sys.executable, "configure.py", *CONFIGURE_ARGS, *extra]
    print("+", " ".join(command), flush=True)
    env = dict(os.environ)
    # (the version and channel the build records are not compared; a
    # release's configure needs update keys this check does not)
    env.pop("HALO_RELEASE_BUILD", None)
    result = subprocess.run(command, cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if result.returncode:
        print(result.stdout[-4000:])
        raise SystemExit("compile flags: configure.py failed")
    text = (ROOT / "build.ninja").read_text(encoding="utf-8")
    _note_left_out(result.stdout, text)
    return text


def dumps(do_configure: bool) -> Dict[str, str]:
    """{rule: its text} for this system's targets"""
    texts: Dict[str, str] = {}
    configurations = CONFIGURATIONS if do_configure else CONFIGURATIONS[:1]
    for name, extra, keep in configurations:
        text = configure(extra) if do_configure else (ROOT / "build.ninja").read_text(encoding="utf-8")
        commands = rule_commands(text)
        for rule, units in compiles(text).items():
            if owner(rule) != system():
                continue
            if keep is not None:
                if rule not in keep:
                    continue
                label = keep[rule]
            else:
                label = rule
            texts[label] = render(label, commands.get(rule, ""), units)
    if do_configure and len(configurations) > 1:
        # (leave build.ninja as the plain configuration has it)
        configure([])
    return texts


def write(path: Path, text: str) -> None:
    # (LF on every system, so that a baseline written on Windows compares)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def baseline_path(rule: str) -> Path:
    return BASELINE_DIR / f"{rule}.txt"


def check(texts: Dict[str, str], most: int) -> int:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    for rule, text in texts.items():
        write(OUT_DIR / f"{rule}.txt", text)
    expected = sorted(path.stem for path in BASELINE_DIR.glob("*.txt") if owner(path.stem) == system())
    failed = False
    missing = [rule for rule in expected if rule not in texts]
    for rule in missing:
        print(f"FAIL {rule}: configure.py wrote no such target here (its baseline is {baseline_path(rule).relative_to(ROOT)})")
        failed = True
    if missing:
        # (most often a toolchain or download that wasn't there, not a change
        # to the flags: configure.py's own words for it)
        print("  configure.py left it out: " + ("; ".join(left_out_reasons) if left_out_reasons else
              "it said nothing about why"))
    for rule in sorted(texts):
        path = baseline_path(rule)
        if not path.exists():
            print(f"FAIL {rule}: no baseline ({path.relative_to(ROOT)}); `python3 tools/compile_flags.py update` writes it")
            failed = True
            continue
        before, after = per_unit(path.read_text(encoding="utf-8")), per_unit(texts[rule])
        gone = sorted(set(before) - set(after))
        added = sorted(set(after) - set(before))
        changed = sorted(unit for unit in set(before) & set(after) if before[unit] != after[unit])
        if not (gone or added or changed):
            print(f"ok   {rule}: {len(after)} units, the same flags")
            continue
        failed = True
        print(f"FAIL {rule}: {len(changed)} units' flags changed, {len(gone)} no longer built, {len(added)} newly built")
        for unit in gone[:most]:
            print(f"  - {unit}")
        for unit in added[:most]:
            print(f"  + {unit}")
        for unit in changed[:most]:
            one, two = before[unit].split(), after[unit].split()
            only_one = [flag for flag in one if flag not in two]
            only_two = [flag for flag in two if flag not in one]
            detail = (f"was only: {' '.join(only_one) or '-'}; now only: {' '.join(only_two) or '-'}"
                      if only_one or only_two else "the same flags in another order")
            print(f"  ~ {unit}: {detail}")
    if failed:
        print(f"compile flags: FAIL (this run's files: {OUT_DIR.relative_to(ROOT)}; a change meant to change "
              "flags updates tools/compile_flags/ with `python3 tools/compile_flags.py update`)")
        return 1
    print("compile flags: PASS")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("action", choices=["check", "update"])
    parser.add_argument("--no-configure", action="store_true",
                        help="read build.ninja as it is (the default configuration only)")
    parser.add_argument("--most", type=int, default=20, help="units listed per change kind (check)")
    args = parser.parse_args()
    texts = dumps(not args.no_configure)
    if not texts:
        print(f"compile flags: configure.py wrote none of {system()}'s targets", file=sys.stderr)
        return 1
    if args.action == "update":
        BASELINE_DIR.mkdir(parents=True, exist_ok=True)
        for rule, text in sorted(texts.items()):
            write(baseline_path(rule), text)
            print(f"wrote {baseline_path(rule).relative_to(ROOT)}")
        return 0
    return check(texts, args.most)


if __name__ == "__main__":
    sys.exit(main())
