#!/usr/bin/env python3
"""A saved game's script stacks, moved with the game state (#2750).

Script threads keep real addresses in the game state: each thread's top
frame, and each frame's previous frame and result. A saved game loaded with
the game state somewhere else has them moved by the difference
(hs_runtime_port_rebase_stacks, from game_state_image_accept). That happens
on the Xbox 360, whose memory window is wherever the console has room that
boot, and on iOS and Android, whose 64-bit window is wherever the system has
room (port/linux/src/xbox_memory.c).

The desktop's 64-bit builds lay the game state out as those do (the data
arrays hold Xbox addresses, the script stacks real ones), at a fixed place.
So this plays it with two copies of one 64-bit build: the build itself, and
the same units compiled again with the Xbox address space elsewhere
(-DXBOX_ADDRESS_SPACE_BASE, as tools/sanitized_build.py does for the
sanitizers):

1. a10 with the build, to a tick where its scripts are running, and a core
   save of it (core_save);
2. a10 with the moved copy, that core loaded (core_load): the game must take
   it, say it moved the scripts' stacks, and its scripts must run on for a
   while without a halt, a corrupted stack or a crash.

    python3 configure.py && ninja macos        # or ninja linux64
    HALO_DATA_ROOT_SCRIPT=~/halo-maps/new-data-root.sh \\
        python3 tools/test_saved_stack_rebase.py --build macos
    ... --build linux64 --xvfb :97              # Linux without a display

Each copy has its own home, save and data folders (renderer_gate.py's Game:
the maps are linked, never copied) and is off the network. Needs the maps;
CI doesn't run it. Exit status 0 on PASS.
"""

import argparse
import os
import shutil
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

import renderer_gate  # noqa: E402
import sanitized_build  # noqa: E402

# (2 TB: the builds' own is 1 TB, or 256 GB on 64-bit ARM Linux)
MOVED_BASE = "0x20000000000ULL"
SAVE_TICK = 300
RUN_SECONDS = 20
BAD = ("corrupted stack", "EXCEPTION", "halted", "game state has been corrupted", "the saved game is not taken")


def logs(folder):
    text = ""
    for path in [folder / "out.log"] + sorted(folder.rglob("debug.txt")):
        if path.is_file():
            text += path.read_text(errors="replace")
    return text


def game_time(game):
    numbers = [int(word) for word in game.command("(game_time)").split() if word.isdigit()]
    return numbers[-1] if numbers else None


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build", default="macos" if sys.platform == "darwin" else "linux64",
                        help="the 64-bit build configured here (macos or linux64)")
    parser.add_argument("--map", default="a10")
    parser.add_argument("--xvfb", help="an X display for Xvfb to start on (Linux without a display)")
    parser.add_argument("--out", type=Path, help="where the runs go (default: a temporary folder, removed)")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    arguments = parser.parse_args()

    binary = ROOT / "build" / arguments.build / "chupathingy"
    moved = ROOT / sanitized_build.build_variant(arguments.build, Path(f"build/{arguments.build}-moved"),
                                                 [f"-DXBOX_ADDRESS_SPACE_BASE={MOVED_BASE}"], [], arguments.jobs)
    out = arguments.out or Path(tempfile.mkdtemp(prefix="stack-rebase-"))
    out.mkdir(parents=True, exist_ok=True)
    failures = []
    try:
        save = out / "save"
        with renderer_gate.Game(binary, arguments.map, "gl", save, "640x360", SAVE_TICK, {}, None, None,
                                arguments.xvfb) as game:
            game.command("core_save", wait=3.0)
        cores = sorted((save / "data").rglob("core.bin"))
        if not cores:
            failures.append("the first copy wrote no core.bin")
        else:
            load = out / "load"
            # (the second copy is let run past the tick it starts at: its
            # scripts go on after the core is loaded)
            with renderer_gate.Game(moved, arguments.map, "gl", load, "640x360", 60,
                                    {"HALO_FREEZE_AT_TICK": "100000"}, None, None, arguments.xvfb) as game:
                target = load / "data" / cores[0].relative_to(save / "data")
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(cores[0], target)
                game.command("core_load", wait=3.0)
                # (the core was saved at the first copy's frozen tick, its
                # game speed 0: debug.freeze_at_tick)
                game.command("game_speed 1", wait=1.0)
                loaded = game_time(game)
                time.sleep(RUN_SECONDS)
                later = game_time(game)
                if game.process.poll() is not None:
                    failures.append(f"the second copy stopped after the core loaded (exit {game.process.returncode})")
                elif loaded is None or later is None or later <= loaded:
                    failures.append(f"the game didn't go on after the core loaded (tick {loaded}, then {later})")
            text = logs(load)
            if "the saved game is taken" not in text:
                failures.append("the core was not taken")
            if "stacks moved with the game state" not in text:
                failures.append("no \"stacks moved\" line: the scripts' stacks were not moved")
            for line in text.splitlines():
                if any(word in line for word in BAD):
                    failures.append(f"log: {line.strip()}")
    except RuntimeError as reason:
        failures.append(str(reason))
    finally:
        if not arguments.out:
            shutil.rmtree(out, ignore_errors=True)
    for failure in failures:
        print("FAIL:", failure)
    print("saved stack rebase:", "FAIL" if failures else "PASS")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
