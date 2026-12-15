#!/usr/bin/env python3
"""A saved game's script stacks, moved with the game state (#2750).

Script threads keep real addresses in the game state: each thread's top
frame, and each frame's previous frame and result. A saved game loaded with
the game state somewhere else (the Xbox 360's memory window can lie
elsewhere in a later boot) has them moved by the difference
(hs_runtime_port_rebase_stacks, from game_state_image_accept).

This plays it on the desktop with the 32-bit Linux build whose Xbox window
goes where HALO_WINDOW_BASE puts it (configure.py --window-rebase, ninja
linux):

1. a10 with the window at one place, to a tick where its scripts are
   running, and a core save of it (core_save);
2. a10 again with the window somewhere else, and that core loaded
   (core_load): the game must say it moved the scripts' stacks, and its
   scripts must run on for a while without a halt, a corrupted stack or a
   crash.

    HALO_DATA_ROOT_SCRIPT=~/halo-maps/new-data-root.sh \\
        python3 tools/test_saved_stack_rebase.py build/linux/chupathingy --xvfb :97

Each copy has its own home, save and data folders (renderer_gate.py's Game:
the maps are linked, never copied) and is off the network. Needs the maps;
CI doesn't run it. Exit status 0 on PASS.
"""

import argparse
import shutil
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

import renderer_gate  # noqa: E402

# (two places for the window: whole multiples of its size, 512 MB on this
# build, 0x80000000 being where it is linked; the log says where it went)
FIRST_BASE = "0x80000000"
SECOND_BASE = "0xa0000000"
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
    parser.add_argument("binary", type=Path, help="the 32-bit Linux build made with configure.py --window-rebase")
    parser.add_argument("--map", default="a10")
    parser.add_argument("--xvfb", help="an X display for Xvfb to start on (Linux without a display)")
    parser.add_argument("--out", type=Path, help="where the runs go (default: a temporary folder, removed)")
    arguments = parser.parse_args()

    out = arguments.out or Path(tempfile.mkdtemp(prefix="stack-rebase-"))
    out.mkdir(parents=True, exist_ok=True)
    failures = []
    try:
        save = out / "save"
        with renderer_gate.Game(arguments.binary.resolve(), arguments.map, "gl", save, "640x360", SAVE_TICK,
                                {"HALO_WINDOW_BASE": FIRST_BASE}, None, None, arguments.xvfb) as game:
            game.command("core_save", wait=3.0)
        cores = sorted((save / "data").rglob("core.bin"))
        if not cores:
            failures.append("the first copy wrote no core.bin")
        else:
            load = out / "load"
            # (the second copy is let run past the tick it starts at: its
            # scripts go on after the core is loaded)
            with renderer_gate.Game(arguments.binary.resolve(), arguments.map, "gl", load, "640x360", 60,
                                    {"HALO_WINDOW_BASE": SECOND_BASE, "HALO_FREEZE_AT_TICK": "100000"}, None,
                                    None, arguments.xvfb) as game:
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
            if f"contiguous window at {SECOND_BASE[2:]}" not in text:
                failures.append(f"the second copy's window isn't at {SECOND_BASE}: nothing moved")
            if "loaded 'core.bin'" not in text and "the saved game is taken" not in text:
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
