#!/usr/bin/env python3
"""asan_report.py RUNDIR... : collect AddressSanitizer / UndefinedBehaviorSanitizer reports from the runs' asan.*,
ubsan.* and out.log, deduplicated by kind + top frames; prints a markdown list (most frequent first).
--frames N (default 3): stack frames in the key. --src ROOT (repeatable): paths shown relative to it."""
import argparse
import collections
import glob
import os
import re
import sys

FRAME = re.compile(r"^\s*#(\d+) 0x[0-9a-f]+ in (\S+) (\S+)")
ASAN = re.compile(r"ERROR: AddressSanitizer: ([\w-]+)")
UBSAN = re.compile(r"^(\S+?):(\d+):(\d+): runtime error: (.*)$")
SKIP = ("__asan", "__ubsan", "__sanitizer", "__interceptor", "compiler-rt", "libclang_rt")


def short(path, root):
    path = path.split(":")[0] if path.count(":") > 2 else path
    for r in root:
        if path.startswith(r):
            return path[len(r):].lstrip("/")
    return path


def parse(path, root, nframes):
    """yields (kind, message, frames) per report in a file"""
    with open(path, errors="replace") as f:
        lines = f.read().splitlines()
    i = 0
    while i < len(lines):
        line = lines[i]
        kind = msg = None
        m = ASAN.search(line)
        u = UBSAN.match(line.strip()) if not m else None
        if m:
            kind, msg = "asan:" + m.group(1), line.split("AddressSanitizer:")[1].strip()
        elif u:
            kind = "ubsan:" + re.sub(r"[0-9a-fx-]{6,}|'[^']*'|\d+", "#", u.group(4))[:80]
            msg = f"{short(u.group(1), root)}:{u.group(2)}: {u.group(4)}"
        if not kind:
            i += 1
            continue
        frames = []
        j = i + 1
        while j < len(lines) and j < i + 80:
            fm = FRAME.match(lines[j])
            if fm:
                func, where = fm.group(2), short(fm.group(3), root)
                if not any(s in func or s in where for s in SKIP):
                    frames.append(f"{func} {where}")
            elif frames and not lines[j].strip():
                break
            elif ASAN.search(lines[j]) or UBSAN.match(lines[j].strip()):
                break
            j += 1
        if u and not frames:
            frames = [msg.split(": ")[0]]
        yield kind, msg, frames[:nframes]
        i = j if j > i else i + 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("runs", nargs="+")
    ap.add_argument("--frames", type=int, default=3)
    ap.add_argument("--src", action="append", default=[])
    a = ap.parse_args()
    root = [r.rstrip("/") + "/" for r in a.src]
    seen = collections.OrderedDict()
    for run in a.runs:
        files = glob.glob(os.path.join(run, "asan.*")) + glob.glob(os.path.join(run, "ubsan.*"))
        # (out.log only when the sanitizers wrote no log of their own: it holds their lines without stacks)
        if not files and os.path.exists(os.path.join(run, "out.log")):
            files = [os.path.join(run, "out.log")]
        for p in files:
            for kind, msg, frames in parse(p, root, a.frames):
                # (the key: kind and frames without their columns - one line's several reports are one)
                key = (kind, tuple(re.sub(r":(\d+):\d+$", r":\1", f) for f in frames) if frames else (msg,))
                e = seen.setdefault(key, {"count": 0, "runs": set(), "msg": msg, "file": p})
                e["count"] += 1
                e["runs"].add(os.path.basename(run.rstrip("/")))
    if not seen:
        print("no sanitizer reports")
        return 0
    for n, ((kind, frames), e) in enumerate(sorted(seen.items(), key=lambda kv: -kv[1]["count"]), 1):
        print(f"### {n}. {kind} (x{e['count']}, runs: {', '.join(sorted(e['runs']))})")
        print(f"- {e['msg'][:300]}")
        for f in frames:
            print(f"  - `{f}`")
        print(f"- log: {e['file']}")
        print()
    return 0


if __name__ == "__main__":
    sys.exit(main())
