"""Every Halo 2 hook in the shared Halo 1 code has been reviewed.

A HALO2(...) line or a HALO_HALO2 block in source/ is compiled into the
builds with Halo 2 mode, and runs in Halo 1 games there too unless it asks
the mode (HALO2_MODE(), halo2_mode_active(), a Halo 2 level's check). One
that changes a Halo 1 game's state without asking (a float's sign, an extra
random number, a different early return) makes a Halo 1 game play apart from
a build without the modes: tools/test_determinism.py --golden with a main
build's golden games finds it, but only after the fact.

tools/halo2_hooks_reviewed.txt lists every such line now (its file and a hash
of its text), each one reviewed as asking the mode or changing no game state.
A new or changed line fails here until it is reviewed and added:

    python3 tools/test_halo2_hooks_reviewed.py --write    # after the review
"""
import hashlib
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIST = ROOT / "tools" / "halo2_hooks_reviewed.txt"
MARKS = ("HALO2(", "HALO2_ELSE(", "#ifdef HALO_HALO2", "#if defined(HALO_HALO2)")


def hooks():
    """(file, hash) for every hook line in source/, in order"""
    found = []
    for path in sorted((ROOT / "source").rglob("*.c")):
        relative = path.relative_to(ROOT).as_posix()
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            if any(mark in line for mark in MARKS):
                text = " ".join(line.split())
                found.append((relative, hashlib.sha1(text.encode("utf-8")).hexdigest()[:16]))
    return found


def listed():
    entries = set()
    for line in LIST.read_text(encoding="utf-8").splitlines():
        if line and not line.startswith("#"):
            name, _, digest = line.rpartition(" ")
            entries.add((name, digest))
    return entries


def test_every_halo2_hook_reviewed():
    reviewed = listed()
    new = [(name, digest) for name, digest in hooks() if (name, digest) not in reviewed]
    assert not new, (
        "Halo 2 hooks in shared code not reviewed yet (does each ask the mode, or change no Halo 1 game state?): "
        + ", ".join(sorted({name for name, _ in new}))
        + ". Review them, then run python3 tools/test_halo2_hooks_reviewed.py --write")


if __name__ == "__main__" and "--write" in sys.argv:
    lines = ["# tools/test_halo2_hooks_reviewed.py: the Halo 2 hooks in source/ reviewed (file, hash of the line's text)"]
    lines += sorted({f"{name} {digest}" for name, digest in hooks()})
    LIST.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"{len(lines) - 1} hooks listed")
