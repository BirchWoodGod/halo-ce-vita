#!/usr/bin/env python3
"""Is the Vita's engine (the chupathingyce submodule) in step with Chupathingy?

The Vita plays the Halo 2 and Halo 3 levels a desktop Chupathingy makes
(Setup's "Set Up Your Vita", chupathingy --make-vita-maps). It takes a made
level only when the numbers that say what made it are its own: a desktop
build of another make writes files the Vita refuses (it says why in its log
and makes the level itself, which a Halo 3 level cannot fit). This reports:

(a) how many commits the submodule is behind Chupathingy's main (fetched as
    it runs into refs/remotes/vita-sync-check/main of the submodule's
    repository; --no-fetch to skip), and
(b) MATCH or MISMATCH of every constant that decides whether the Vita takes a
    made file, between the submodule and main - or a tree or a git ref given
    with --against: the Halo 3 make's version and its modules', the pixel
    pack's, the tag image's and the bind's magic and versions, the pixel
    pack's record (its field list), the bind's tables' layouts (their field
    lists), the Halo 3 sound pack's version, the made folders' formats and
    delta index, and the Halo 2 builder versions a Vita level file is keyed by.

Exit status: 0 MATCH, 1 MISMATCH, 2 a constant not found or a bad command
line. Reads sources only: seconds.

    python3 tools/vita_engine_sync_check.py                       # against main, fetched
    python3 tools/vita_engine_sync_check.py --against v0.9.3b     # a tag or branch of the submodule's repository
    python3 tools/vita_engine_sync_check.py --against ../chupathingyce-0.9.3b   # a checkout
"""
import argparse
import hashlib
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAIN_URL = "https://github.com/ChupathingyCE/chupathingyce.git"
FETCHED = "refs/remotes/vita-sync-check/main"

H2 = "port/linux/game/halo2/"
H3 = "port/linux/game/halo3/"
# (name, file, the regex whose group 1 is its value)
CONSTANTS = [
    ("H3_LEVEL_MAKE_VERSION", H2 + "h3_level.h", r"H3_LEVEL_MAKE_VERSION\s*=\s*(\d+)"),
    ("H3_LEVEL_BSP_VERSION", H2 + "h3_level.h", r"H3_LEVEL_BSP_VERSION\s*=\s*(\d+)"),
    ("H3_LEVEL_BITMAPS_VERSION", H2 + "h3_level.h", r"H3_LEVEL_BITMAPS_VERSION\s*=\s*(\d+)"),
    ("H3_LEVEL_LIGHT_VERSION", H2 + "h3_level.h", r"H3_LEVEL_LIGHT_VERSION\s*=\s*(\d+)"),
    ("PIXEL_PACK_MAGIC", H2 + "h3_level.c", r"#define PIXEL_PACK_MAGIC\s+(0x[0-9A-Fa-f]+)"),
    ("PIXEL_PACK_VERSION", H2 + "h3_level.c", r"PIXEL_PACK_VERSION\s*=\s*(\d+)"),
    ("H3_VITA_MAPS_FORMAT", H2 + "h3_level.c", r"H3_VITA_MAPS_FORMAT\s*=\s*(\d+)"),
    ("LEVEL_IMAGE_VERSION", H2 + "h3_level.c", r"LEVEL_IMAGE_VERSION\s*=\s*(\d+)"),
    ("LEVEL_IMAGE_MAGIC", H2 + "h3_level.c", r"#define LEVEL_IMAGE_MAGIC\s+(0x[0-9A-Fa-f]+)"),
    ("LEVEL_BIND_VERSION", H2 + "h3_level.c", r"LEVEL_BIND_VERSION\s*=\s*(\d+)"),
    ("LEVEL_BIND_MAGIC", H2 + "h3_level.c", r"#define LEVEL_BIND_MAGIC\s+(0x[0-9A-Fa-f]+)"),
    ("H3_SOUND_PACK_VERSION", H3 + "h3_sound_pack.h", r"H3_SOUND_PACK_VERSION\s*=\s*(\d+)"),
    ("DELTA_VERSION", H2 + "made_delta.c", r"DELTA_VERSION\s*=\s*(\d+)"),
    ("H2_LEVEL_BUILDER_VERSION", H2 + "h2_level.h", r"H2_LEVEL_BUILDER_VERSION\s*=\s*([0-9+* ]+?),"),
    ("H2_MAKE_VERSION", H2 + "h2_level.h", r"H2_MAKE_VERSION\s*=\s*(\d+)"),
    ("H2_VITA_MAPS_FORMAT", H2 + "h2_level.h", r"H2_VITA_MAPS_FORMAT\s*=\s*(\d+)"),
    # (the Halo 2 and Halo 3 modes' network build stamp: a joiner whose stamp is the host's other leaves the game, "the
    # host runs another build" - the Vita must send main's to play with PC copies)
    ("H2_NET_BUILD_STAMP", H2 + "h2_net_stamp.c", r"#define H2_NET_BUILD_STAMP\s+(\d+)"),
]
# (the Vita make's own: its make version steps - 31 the Vita's make on a PC, 32 the pixel pack, tag image and bind, 33 the
# same choices on a 64-bit PC and the Vita - and the made files' formats main has none of once the setup page is the Vita's
# alone (main reverted it, chupathingyce #4625): a main below the Vita's make version by these steps alone, or without
# these numbers at all, still makes what the Vita reads)
VITA_MAKE_STEPS = {31, 32, 33}
VITA_ONLY = {"H3_LEVEL_BSP_VERSION", "H3_LEVEL_BITMAPS_VERSION", "H3_LEVEL_LIGHT_VERSION", "PIXEL_PACK_MAGIC",
             "PIXEL_PACK_VERSION", "H3_VITA_MAPS_FORMAT", "LEVEL_IMAGE_VERSION", "LEVEL_IMAGE_MAGIC", "LEVEL_BIND_VERSION",
             "LEVEL_BIND_MAGIC", "H3_SOUND_PACK_VERSION", "DELTA_VERSION", "H2_VITA_MAPS_FORMAT",
             "H2_GEOMETRY_TABLE_VERSION", "pixel pack record", "bind layouts"}


def accepted(name, here, there):
    """whether the engine's value and main's differ only by the Vita make's own: a constant main has none of, or main's
    make version below the engine's by the Vita make's steps alone"""
    if here == there:
        return True
    if there is None and name in VITA_ONLY:
        return True
    if name == "H3_LEVEL_MAKE_VERSION" and str(here).isdigit() and str(there).isdigit() and int(there) < int(here):
        return set(range(int(there) + 1, int(here) + 1)) <= VITA_MAKE_STEPS
    return False


# (the Halo 2 make's other builders, wherever they are defined)
SEARCHED = ["H2_WEAPONS_BUILDER_VERSION", "H2_OBJANIM_BUILDER_VERSION", "H2_MATERIALS_BUILDER_VERSION",
            "H2_MENU_FILE_VERSION", "H2_GEOMETRY_TABLE_VERSION"]
# (the layouts the made files are written in: the pixel pack's record and the bind's tables, as field lists)
LAYOUT_FILES = [H2 + name for name in ("h3_level.c", "h3_sandbox.c", "h3_equipment.c", "h3_forge.c", "h3_frame.c",
                                       "h3_grenades.c", "h3_objphys.c", "h3_spec_weapons.c", "h3_vehicle_stall.c",
                                       "made_bind.h", "made_bind.c")]


class Tree:
    """a checkout's files, or a git ref's (of the submodule's repository)"""

    def __init__(self, where, ref=None):
        self.where, self.ref = where, ref

    def read(self, path):
        if self.ref:
            result = subprocess.run(["git", "-C", self.where, "show", f"{self.ref}:{path}"], capture_output=True)
            return result.stdout.decode("utf-8", "replace") if result.returncode == 0 else None
        try:
            with open(os.path.join(self.where, path), encoding="utf-8", errors="replace") as f:
                return f.read()
        except OSError:
            return None

    def files(self, folder):
        if self.ref:
            out = subprocess.run(["git", "-C", self.where, "ls-tree", "-r", "--name-only", self.ref, folder],
                                 capture_output=True, text=True).stdout
            return [line for line in out.splitlines() if line.endswith((".c", ".h", ".inc"))]
        found = []
        for base, _, names in os.walk(os.path.join(self.where, folder)):
            found += [os.path.relpath(os.path.join(base, n), self.where) for n in names if n.endswith((".c", ".h", ".inc"))]
        return found


def constants(tree):
    values = {}
    for name, path, pattern in CONSTANTS:
        text = tree.read(path)
        match = re.search(pattern, text) if text else None
        values[name] = " ".join(match.group(1).split()) if match else None
    texts = {path: tree.read(path) for path in tree.files(H2) + tree.files(H3)}
    for name in SEARCHED:
        values[name] = None
        for text in texts.values():
            match = re.search(rf"\b{name}\s*=\s*([0-9+* x]+?)[,\n]", text or "") or \
                re.search(rf"#define {name}\s+([0-9]+)", text or "")
            if match:
                values[name] = " ".join(match.group(1).split())
                break
    # (the pixel pack's record: PP_BITMAP_FIELDS's text, as it is written)
    level = tree.read(H2 + "h3_level.c") or ""
    match = re.search(r"#define PP_BITMAP_FIELDS\(S, A, C, P\)(.*?)\n\n", level, re.S)
    values["pixel pack record"] = hashlib.sha1(" ".join(match.group(1).split()).encode()).hexdigest()[:12] if match else None
    # (the bind's tables: every MADE_BIND_ field line of the units that bind)
    lines = []
    for path in LAYOUT_FILES:
        lines += [" ".join(line.split()) for line in (tree.read(path) or "").splitlines() if "MADE_BIND_" in line]
    values["bind layouts"] = hashlib.sha1("\n".join(lines).encode()).hexdigest()[:12] if lines else None
    return values


# (the releases a sync must hold: 0.9.3a's fixes - a profile's saves kept apart, each game its own - are on a release
# branch, and main took them back only later)
RELEASED = ("v0.9.3a",)


def released_contained(engine, against_ref, label):
    """(c) whether against_ref, and the engine, hold every tag of RELEASED (fetched from Chupathingy when missing)"""
    every = True
    for tag in RELEASED:
        local = f"refs/remotes/vita-sync-check/{tag}"
        have = subprocess.run(["git", "-C", engine, "rev-parse", "--verify", "--quiet", f"{local}^{{commit}}"],
                              capture_output=True, text=True)
        if have.returncode:
            subprocess.run(["git", "-C", engine, "fetch", "--quiet", "--no-tags", MAIN_URL, f"+refs/tags/{tag}:{local}"],
                           capture_output=True, text=True)
        def holds(ref):
            return subprocess.run(["git", "-C", engine, "merge-base", "--is-ancestor", local, ref],
                                  capture_output=True).returncode == 0
        in_against, in_engine = holds(against_ref), holds("HEAD")
        if not in_against:
            every = False
            print(f"(c) {tag} NOT CONTAINED in {label}: merge the {tag} tag too")
        else:
            print(f"(c) {tag} contained in {label}")
        print(f"    the engine {'holds' if in_engine else 'does not hold'} {tag}")
    return every


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--engine", default=os.path.join(ROOT, "chupathingyce"), help="the Vita's engine (the submodule)")
    parser.add_argument("--against", help="a checkout, or a ref of the engine's repository (default: main, fetched)")
    parser.add_argument("--no-fetch", action="store_true", help="use the last fetched main")
    args = parser.parse_args()

    engine = Tree(args.engine)
    behind = None
    if not args.no_fetch and not args.against:
        # (VITA_SYNC_FETCH_FILTER=tree:0 - CI's, in a partial clone -: main's commits alone, its files as read)
        fetch_filter = [f"--filter={os.environ['VITA_SYNC_FETCH_FILTER']}"] if os.environ.get("VITA_SYNC_FETCH_FILTER") else []
        fetched = subprocess.run(["git", "-C", args.engine, "fetch", "--quiet", "--no-tags", *fetch_filter, MAIN_URL,
                                  f"+main:{FETCHED}"], capture_output=True, text=True)
        if fetched.returncode:
            print("could not fetch Chupathingy's main: " + fetched.stderr.strip()[:200])
    against_ref = None
    if args.against and os.path.isdir(args.against):
        against = Tree(args.against)
        label = args.against
    else:
        against_ref = args.against or FETCHED
        # (a tag or branch name - v0.9.3b, main -: Chupathingy's, fetched fresh, never a local name of the same
        # spelling, which may be anything; a full ref or a commit of this repository as it is)
        local_only = args.against and (args.against.startswith("refs/") or
                                       re.fullmatch(r"[0-9a-f]{7,40}", args.against) is not None)
        if args.against and not local_only:
            local = f"refs/remotes/vita-sync-check/{args.against.replace('/', '-')}"
            for remote_ref in (f"refs/tags/{args.against}", f"refs/heads/{args.against}"):
                got = subprocess.run(["git", "-C", args.engine, "fetch", "--quiet", "--no-tags", MAIN_URL,
                                      f"+{remote_ref}:{local}"], capture_output=True, text=True)
                if got.returncode == 0:
                    print(f"fetched {remote_ref} from Chupathingy as {local}")
                    against_ref = local
                    break
            else:
                print(f"{args.against}: not fetched from {MAIN_URL}")
                return 2
        against = Tree(args.engine, against_ref)
        label = against_ref
        count = subprocess.run(["git", "-C", args.engine, "rev-list", "--count", f"HEAD..{against_ref}"],
                               capture_output=True, text=True)
        behind = count.stdout.strip() if count.returncode == 0 else None
    if behind is not None:
        print(f"(a) the engine is {behind} commits behind {label}")
    released_missing = against_ref is not None and not released_contained(args.engine, against_ref, label)
    mine, theirs = constants(engine), constants(against)
    missing = [name for name, value in mine.items() if value is None]
    differ = [(name, mine[name], theirs.get(name)) for name in mine if not accepted(name, mine[name], theirs.get(name))]
    for name in mine:
        same = mine[name] == theirs.get(name)
        note = "" if same else "(the Vita make's own)" if accepted(name, mine[name], theirs.get(name)) else "<- differs"
        print(f"    {name:28} {mine[name]!s:24} {theirs.get(name)!s:24} {note}")
    if missing:
        print("not found in the engine: " + ", ".join(missing))
        return 2
    print(f"(b) {'MATCH' if not differ else 'MISMATCH'}: the made files' numbers, the engine against {label}")
    for name, here, there in differ:
        print(f"    MISMATCH {name}: the engine {here}, {label} {there}")
    if released_missing and args.against:
        return 1
    return 1 if differ else 0


if __name__ == "__main__":
    sys.exit(main())
