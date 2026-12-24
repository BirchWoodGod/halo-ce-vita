#!/usr/bin/env python3
"""rd_lower.h's input sweep (docs/renderer-gate.md): every input of the
lowering the rd_ draw hash is built on lands in the field it should, and
the inputs that land nowhere are a reviewed list, each with its reason.

tools/tests/rd_lower/sweep.c is compiled for the host and run: it sets each
of the game's render states, each stage's texture stage states and each of
the lowering's other inputs to a run of marker values in turn, and names the
fields of the pipeline key, the pixel variant, the draw record and the
stages' values that changed. tools/tests/rd_lower/expected.txt is the table
it must match: an input's fields, or "-" and why it maps to nothing. Stage
states are listed for stage 0; stages 1 to 3 must give the same with their
own stage's fields. A new input the lowering reads, one it stops reading, or
one read into the wrong field fails here. No maps, no game: needs clang or
cc.

    python3 tools/test_rd_lower.py
    python3 -m pytest -q tools/test_rd_lower.py
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TESTS = ROOT / "tools" / "tests" / "rd_lower"
EXPECTED = TESTS / "expected.txt"
XDK = ROOT / "port" / "include" / "xdk" / "xdk_pdb.h"
STAGES = 4


def names():
    """the render states' and the texture stage states' names by number
    (the first name a number has; an unnamed number as D3DRS_<n>)"""
    text = XDK.read_text()
    render, stage = {}, {}
    # (the enums' bounds, which share a number with a state)
    bounds = {"D3DRS_PS_MAX", "D3DRS_SIMPLE_MAX", "D3DRS_DEFERRED_MAX", "D3DRS_MAX", "D3DTSS_DEFERRED_MAX",
              "D3DTSS_MAX", "D3DTSS_MAXSTAGES"}
    for name, value in re.findall(r"\b(D3DRS_[A-Z0-9_]+) = (\d+)", text):
        if name not in bounds:
            render.setdefault(int(value), name)
    for name, value in re.findall(r"\b(D3DTSS_[A-Z0-9_]+) = (\d+)", text):
        if name not in bounds:
            stage.setdefault(int(value), name)
    return render, stage


def run_sweep():
    compiler = shutil.which("clang") or shutil.which("cc")
    if not compiler:
        raise RuntimeError("no C compiler (clang or cc)")
    with tempfile.TemporaryDirectory() as folder:
        binary = Path(folder) / "sweep"
        subprocess.run([compiler, "-std=gnu11", "-w", "-fms-extensions", "-I", ROOT / "port" / "include",
                        "-I", ROOT / "port" / "include" / "xdk", "-I", ROOT / "source", "-I",
                        ROOT / "port" / "linux" / "src", TESTS / "sweep.c", "-o", binary], check=True)
        output = subprocess.run([binary], check=True, capture_output=True, text=True).stdout
    found = {}
    for line in output.splitlines():
        key, _, fields = line.partition(":")
        found[key] = fields.split(",") if fields.strip() else []
        found[key] = [field.strip() for field in found[key]]
    return found


def table(found):
    """the sweep as the table's lines: name, fields (stage 0's)"""
    render, stage = names()
    rows = []
    for key, fields in found.items():
        kind, _, number = key.partition(" ")
        if kind == "rs":
            rows.append((render.get(int(number), f"D3DRS_{number}"), fields))
        elif kind == "ts0":
            rows.append((stage.get(int(number), f"D3DTSS_{number}"), fields))
        elif kind == "input":
            rows.append((f"input.{number}", fields))
    return rows


def read_expected():
    expected = {}
    for line in EXPECTED.read_text().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        name, _, rest = line.partition(":")
        rest = rest.strip()
        if rest.startswith("-"):
            reason = rest[1:].strip()
            expected[name.strip()] = ([], reason)
        else:
            expected[name.strip()] = (sorted(field.strip() for field in rest.split(",")), None)
    return expected


def check():
    found = run_sweep()
    expected = read_expected()
    problems = []
    rows = table(found)
    for name, fields in rows:
        if name not in expected:
            problems.append(f"{name}: not in expected.txt (lowers to {', '.join(fields) or 'nothing'})")
            continue
        want, reason = expected[name]
        if sorted(fields) != want:
            problems.append(f"{name}: lowers to {', '.join(sorted(fields)) or 'nothing'}, expected "
                            f"{', '.join(want) or 'nothing'}")
        if not want and not reason:
            problems.append(f"{name}: maps to nothing without a reason")
    for name in expected.keys() - {name for name, _ in rows}:
        problems.append(f"{name}: in expected.txt, not an input")
    # (each stage as stage 0, in its own fields: the stage is the first index)
    for key, fields in found.items():
        match = re.match(r"ts(\d) (\d+)$", key)
        if not match or match.group(1) == "0":
            continue
        stage = match.group(1)
        want = sorted(field.replace("[0]", f"[{stage}]", 1) for field in found[f"ts0 {match.group(2)}"])
        if sorted(fields) != want:
            problems.append(f"stage {stage} state {match.group(2)}: lowers to {', '.join(sorted(fields))}, "
                            f"expected {', '.join(want)}")
    return len(rows), problems


def test_rd_lower_sweep():
    count, problems = check()
    assert not problems, "\n".join(problems)


if __name__ == "__main__":
    count, problems = check()
    for problem in problems:
        print(problem)
    if problems:
        sys.exit(1)
    print(f"rd_lower.h: {count} inputs land where expected.txt says")
