#!/usr/bin/env python3
"""Builds a game commit in the console repositories that need an SDK, and
waits for their builds (docs/ci.md, "Console gates").

    python3 tools/console_gates.py --game-ref SHA [--console xbox] [--console xbox360]
        [--size-report-only] [--timeout SECONDS] [--summary FILE]

For each console, it starts that repository's Build (build.yml on its main,
on the self-hosted SDK runner) with game-ref=SHA, waits for it, and prints
one line: the console, passed or failed, and the run's address. The original
Xbox's run also checks the image against warthog-xbox's
baseline/xbox-size.json (tools/xbox_size.py there); with --size-report-only
it reports the size without failing on it, and its comparison is read back
from the run's xbox-size artifact. The console repositories only take a
commit that is on one of the game's branches, so a fork's pull request
can't be built this way.

Needs gh, and GH_TOKEN with Actions read and write on the console
repositories (CONSOLE_GATES_TOKEN in CI). Without a token it says so and
exits 0, so a missing secret never fails a pull request. If the job is
stopped, the runs it started are cancelled.

Exit status 0 when every build passed, 1 when one failed or timed out,
2 on an error (a console repository that doesn't take game-ref yet, say).
"""
import argparse
import json
import os
import re
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from typing import Dict, List, Optional

ORGANIZATION = "ChupathingyCE"
CONSOLES = {
    "xbox": {"repository": "warthog-xbox", "name": "Original Xbox", "size": True},
    "xbox360": {"repository": "warthog-360", "name": "Xbox 360", "size": False},
}
RUN_URL = re.compile(r"/actions/runs/(\d+)")
POLL_SECONDS = 30

started: List[Dict[str, str]] = []


def gh(*arguments: str, check: bool = True) -> subprocess.CompletedProcess:
    return subprocess.run(["gh", *arguments], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                          check=check)


def dispatch(repository: str, inputs: Dict[str, str]) -> str:
    """starts the build and gives its run's id (from the dispatch's answer, or
    the newest dispatched run since)"""
    since = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(time.time() - 5))
    fields = [part for key, value in inputs.items() for part in ("-f", f"{key}={value}")]
    result = gh("workflow", "run", "build.yml", "-R", repository, "--ref", "main", *fields, check=False)
    if result.returncode != 0 and "nexpected input" in result.stderr and len(inputs) > 1:
        # (a build.yml from before the size inputs: the commit alone)
        print(f"{repository}: its build takes only game-ref; starting it with that", flush=True)
        result = gh("workflow", "run", "build.yml", "-R", repository, "--ref", "main", "-f",
                    f"game-ref={inputs['game-ref']}", check=False)
    if result.returncode != 0:
        raise RuntimeError(f"{repository}: the build didn't start: {(result.stderr or result.stdout).strip()}")
    match = RUN_URL.search(result.stdout + result.stderr)
    if match:
        return match.group(1)
    for _ in range(12):
        time.sleep(5)
        runs = json.loads(gh("run", "list", "-R", repository, "--workflow", "build.yml", "--event",
                             "workflow_dispatch", "--created", f">={since}", "--json", "databaseId",
                             "-L", "1").stdout or "[]")
        if runs:
            return str(runs[0]["databaseId"])
    raise RuntimeError(f"{repository}: the build started, but its run wasn't found")


def wait(repository: str, run: str, deadline: float) -> Dict:
    while True:
        view = json.loads(gh("run", "view", run, "-R", repository, "--json", "status,conclusion,url").stdout)
        if view["status"] == "completed":
            return view
        if time.time() > deadline:
            view["conclusion"] = "timed out"
            return view
        time.sleep(POLL_SECONDS)


def size_line(repository: str, run: str) -> Optional[str]:
    """the original Xbox's size against its baseline, from the run's artifact"""
    with tempfile.TemporaryDirectory() as folder:
        result = gh("run", "download", run, "-R", repository, "-p", "xbox-size-*", "-D", folder, check=False)
        if result.returncode != 0:
            return None
        reports = list(Path(folder).rglob("xbox-size-report.json"))
        if not reports:
            return None
        report = json.loads(reports[0].read_text())
    image = report.get("image", {})
    before, after = image.get("before"), image.get("after")
    if before is None or after is None:
        return None
    change = after - before
    text = f"image {after} bytes, baseline {before} ({'+' if change > 0 else ''}{change})"
    if report.get("grew"):
        text += "; bigger: " + "; ".join(report["grew"])
    return text


def cancel_started(*_) -> None:
    for run in started:
        gh("run", "cancel", run["run"], "-R", run["repository"], check=False)
    sys.exit(1)


def main(argv: Optional[List[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--game-ref", required=True)
    parser.add_argument("--console", action="append", choices=sorted(CONSOLES))
    parser.add_argument("--size-report-only", action="store_true")
    parser.add_argument("--timeout", type=int, default=3600)
    parser.add_argument("--summary", type=Path)
    args = parser.parse_args(argv)
    consoles = args.console or sorted(CONSOLES)

    lines: List[str] = []

    def say(line: str) -> None:
        print(line, flush=True)
        lines.append(line)

    if not os.environ.get("GH_TOKEN"):
        say("Console gates: no token (CONSOLE_GATES_TOKEN), so the SDK consoles weren't built: "
            + ", ".join(CONSOLES[c]["name"] for c in consoles))
        if args.summary:
            with args.summary.open("a") as summary:
                summary.write("\n".join(lines) + "\n")
        return 0
    if not re.fullmatch(r"[0-9a-f]{7,40}|[A-Za-z0-9._/-]+", args.game_ref) or args.game_ref.startswith("-"):
        print(f"console_gates: {args.game_ref} is not a commit or a branch", file=sys.stderr)
        return 2

    signal.signal(signal.SIGTERM, cancel_started)
    signal.signal(signal.SIGINT, cancel_started)
    status = 0
    try:
        for console in consoles:
            repository = f"{ORGANIZATION}/{CONSOLES[console]['repository']}"
            inputs = {"game-ref": args.game_ref}
            if CONSOLES[console]["size"] and args.size_report_only:
                inputs["size-report-only"] = "true"
            try:
                run = dispatch(repository, inputs)
            except RuntimeError as error:
                say(f"{CONSOLES[console]['name']}: not built: {error}")
                status = 2
                continue
            started.append({"repository": repository, "run": run, "console": console})
        deadline = time.time() + args.timeout
        for entry in started:
            console = entry["console"]
            view = wait(entry["repository"], entry["run"], deadline)
            passed = view.get("conclusion") == "success"
            line = f"{CONSOLES[console]['name']}: {'passed' if passed else view.get('conclusion') or 'failed'}, {view['url']}"
            if CONSOLES[console]["size"]:
                size = size_line(entry["repository"], entry["run"])
                if size:
                    line += f" ({size})"
            say(line)
            if not passed:
                status = 1
    except RuntimeError as error:
        print(f"console_gates: {error}", file=sys.stderr)
        lines.append(f"Console gates: {error}")
        status = 2
    finally:
        started.clear()
        if args.summary:
            with args.summary.open("a") as summary:
                summary.write("### Console gates\n\n" + "\n".join(f"- {line}" for line in lines) + "\n")
    return status


if __name__ == "__main__":
    sys.exit(main())
