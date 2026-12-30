#!/usr/bin/env python3
"""The module manifest (tools/modules.txt): every source file the builds
compile, with its module, its unit set and its tags.

Every build tool (configure.py's tools/*_build.py, and the console
repositories' build.py through tools/console_build.py) asks this module for
its units instead of listing a folder or testing a file's name, so where a
file sits decides nothing: a file moves to another folder by moving it and
changing its line here, and nothing else.

    path                              module        set        tags
    port/linux/src/posix_update.c     services      platform   host-abi tls

- module: the piece of the game the file belongs to (docs/modules.md). The
  builds don't read it yet; it is where the file is going.
- set: which units a build compiles it as -- the decomp's sources (game),
  the port's units that see the game as its sources do (port-game), the
  platform layer (platform), the dedicated server's director (director),
  a platform's own (windows, android-host, macos, ...). Each set is
  compiled the way its folder was before the manifest.
- tags: what a build does differently for one file (host-abi: the host's
  own ABI, as posix_*.c had by name; tls: Mbed TLS's headers; version:
  the version's defines; no-lp64: not in the 64-bit builds ...). The tags
  each build reads are in docs/modules.md.

    python3 tools/modules.py check     # the manifest matches the tree (CI)
    python3 tools/modules.py where forge.c
    python3 tools/modules.py list platform --tag host-abi
    python3 tools/modules.py list platform --without not-console
"""

import argparse
import re
import subprocess
import sys
from pathlib import Path
from typing import Dict, Iterable, List, NamedTuple, Optional, Sequence, Tuple

GAME_ROOT = Path(__file__).resolve().parent.parent
MANIFEST = Path("tools/modules.txt")

# the folders whose sources the manifest has to list: every C, C++,
# Objective-C or assembly file under them (but tests and third-party code)
COVERED = ("source/", "port/common/", "port/linux/game/", "port/linux/src/", "port/linux/host/", "port/windows/",
           "port/android/", "port/macos/", "port/unix/", "port/console/", "server/platform/")
UNCOVERED = re.compile(r"(^|/)(tests|third_party)/")
SOURCE_SUFFIXES = (".c", ".cc", ".cpp", ".m", ".mm", ".S")


class Entry(NamedTuple):
    path: str
    module: str
    set: str
    tags: Tuple[str, ...]


class Manifest:
    """tools/modules.txt, read under a game's root"""

    def __init__(self, root: Path = Path(".")) -> None:
        self.root = Path(root)
        self.entries: List[Entry] = []
        self.by_path: Dict[str, Entry] = {}
        text = (GAME_ROOT / MANIFEST).read_text(encoding="utf-8")
        for number, line in enumerate(text.splitlines(), 1):
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            words = line.split()
            if len(words) < 3:
                raise ValueError(f"{MANIFEST}:{number}: a path, a module and a set, then tags: {line}")
            # (a path with a space is written with %20)
            entry = Entry(words[0].replace("%20", " "), words[1], words[2], tuple(words[3:]))
            if entry.path in self.by_path:
                raise ValueError(f"{MANIFEST}:{number}: {entry.path} is listed twice")
            self.entries.append(entry)
            self.by_path[entry.path] = entry

    def _path(self, entry: Entry) -> Path:
        return self.root / entry.path

    def _key(self, path: Path) -> str:
        """a path's spelling in the manifest (relative to the game's root)"""
        path = Path(path)
        try:
            path = path.relative_to(self.root)
        except ValueError:
            pass
        return path.as_posix()

    def units(self, *sets: str, tag: Optional[str] = None, without: Sequence[str] = ()) -> List[Path]:
        """the sources of these sets (with that tag, without those), in path
        order (a folder's sorted glob's order, when the set is one folder)"""
        found = [self._path(entry) for entry in self.entries
                 if entry.set in sets and (tag is None or tag in entry.tags)
                 and not any(other in entry.tags for other in without)]
        return sorted(found)

    def tagged(self, tag: str) -> List[Path]:
        """every source with the tag, of any set, in path order"""
        return sorted(self._path(entry) for entry in self.entries if tag in entry.tags)

    def entry(self, path: Path) -> Optional[Entry]:
        return self.by_path.get(self._key(path))

    def has(self, path: Path, tag: str) -> bool:
        entry = self.entry(path)
        return entry is not None and tag in entry.tags

    def module(self, path: Path) -> Optional[str]:
        entry = self.entry(path)
        return entry.module if entry else None

    def find(self, name: str, set: Optional[str] = None) -> Path:
        """the one source of that file name (of that set): for a build that
        names its units (a console's list of the port's game units), so that
        it finds them wherever they are"""
        found = [entry for entry in self.entries
                 if Path(entry.path).name == name and (set is None or entry.set == set)]
        if len(found) != 1:
            where = f" in set {set}" if set else ""
            raise KeyError(f"{MANIFEST}: {len(found)} sources named {name}{where}")
        return self._path(found[0])

    def names(self, tag: str) -> Tuple[str, ...]:
        """the file names of the sources with the tag"""
        return tuple(sorted(Path(entry.path).name for entry in self.entries if tag in entry.tags))


_manifests: Dict[str, Manifest] = {}


def manifest(root: Path = Path(".")) -> Manifest:
    """the manifest, its paths under root (the game's own: "." from its
    root, a console repository's submodule from there), read once"""
    key = Path(root).as_posix()
    if key not in _manifests:
        _manifests[key] = Manifest(Path(root))
    return _manifests[key]


def configure_inputs() -> List[Path]:
    """what re-runs configure.py: the manifest"""
    return [MANIFEST, Path(__file__).relative_to(GAME_ROOT) if Path(__file__).is_absolute() else Path(__file__)]


# ---------- the check

def tracked_sources() -> List[str]:
    listed = subprocess.run(["git", "ls-files", "-z", *COVERED], cwd=GAME_ROOT, capture_output=True, text=True,
                            check=True).stdout
    return sorted(path for path in listed.split("\0")
                  if path.endswith(SOURCE_SUFFIXES) and not UNCOVERED.search(path))


def check() -> int:
    listed = manifest(GAME_ROOT)
    tracked = set(tracked_sources())
    missing = sorted(tracked - set(listed.by_path))
    gone = sorted(path for path in listed.by_path if not (GAME_ROOT / path).is_file())
    for path in missing:
        print(f"{MANIFEST}: {path} is not listed: add a line (path, module, set, tags); the files beside it show "
              "which set and tags it takes")
    for path in gone:
        print(f"{MANIFEST}: {path} is listed but not there: change or remove its line")
    # (port/linux/port.json's lists, which the console ports read until they
    # take the manifest: the same files)
    import json
    config = json.loads((GAME_ROOT / "port" / "linux" / "port.json").read_text(encoding="utf-8"))
    unbuilt = {entry.path for entry in listed.entries if entry.set == "unbuilt" and entry.path.endswith(".c")}
    differ = []
    if set(config["game"].get("exclude", [])) != unbuilt:
        differ.append("port/linux/port.json's game exclude is not the manifest's unbuilt .c files")
    if set(config.get("lp64", {}).get("exclude", [])) != {path.as_posix() for path in
                                                            Manifest(Path(".")).tagged("no-lp64")}:
        differ.append("port/linux/port.json's lp64 exclude is not the manifest's no-lp64 tag")
    for line in differ:
        print(f"{MANIFEST}: {line}")
    if missing or gone or differ:
        return 1
    print(f"{MANIFEST}: {len(listed.entries)} sources, every one there and every source listed")
    return 0


def main(arguments: Iterable[str] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = parser.add_subparsers(dest="action", required=True)
    sub.add_parser("check", help="the manifest matches the tree")
    where = sub.add_parser("where", help="a file's line")
    where.add_argument("name")
    listing = sub.add_parser("list", help="a set's sources")
    listing.add_argument("set", nargs="+")
    listing.add_argument("--tag")
    listing.add_argument("--without", action="append", default=[], metavar="TAG",
                         help="leave out the sources with this tag (may be given more than once)")
    args = parser.parse_args(arguments)
    if args.action == "check":
        return check()
    listed = manifest(GAME_ROOT)
    if args.action == "where":
        for entry in listed.entries:
            if Path(entry.path).name == args.name or entry.path == args.name:
                print(" ".join([entry.path, entry.module, entry.set, *entry.tags]))
        return 0
    for path in listed.units(*args.set, tag=args.tag, without=args.without):
        print(path.relative_to(GAME_ROOT).as_posix())
    return 0


if __name__ == "__main__":
    sys.exit(main())
