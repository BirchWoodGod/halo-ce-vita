#!/usr/bin/env python3
"""The draw-stream hash (debug.draw_hash, #1553): show that a change to the
renderer draws the same frames, by hashes of what the game hands the
renderer, frame by frame, rather than by pictures.

With debug.draw_hash on, the game logs a line each frame
(port/linux/src/d3d8_draw_hash.inl):

    draw hash: frame <n> tick <t> draws <d> clears <c> stream <hex> set <hex> picture <hex or ->

- stream: every draw and clear the game handed the renderer, in order;
- set: the same draws in any order (a change that only moves draws keeps it);
- picture: the frame's colours as drawn (OpenGL only).

On bgfx a second line each frame has the rd_ hash: the same draws as the
renderer interface has them (source/rasterizer/render_device.h: each draw's
pipeline key and what goes with it, its constants, textures and vertices),
taken in the backend rather than at the Direct3D 8 layer. Where both runs
have it, its stream and set count with the others: a calling file moved
onto the interface must leave them as they were.

run: one build, started with settings A and with settings B (environment
variables: a runtime switch of the change under test, off against on),
on each --map, as a repeatable run (debug.fixed_step: every frame one tick,
display.interpolation on) that stops at --tick (debug.freeze_at_tick) and
draws --frozen frames more. Each tick's frame of A is compared with B's:

    python3 tools/draw_hash.py run build/linux64/chupathingy --out /tmp/dh --xvfb :96 \\
        --a HALO_MY_SWITCH=0 --b HALO_MY_SWITCH=1 --map b30 --map d40

--b-binary plays B with another build (the one before a change), so two
builds are compared rather than two settings; --renderer bgfx plays both on
bgfx (no picture hash there: the rd_ hash takes its place).
tools/safety_net.py runs it that way.

A map is as init.txt's map_name, played solo with no input: a campaign
level's start (its cinematic, its AI) or a multiplayer map's empty game.
(renderer_gate's recorded action games are a hosted network game, whose
ticks wait on the wall clock: they stall under debug.fixed_step.) --repeat
runs A once more and leaves out of the verdict every tick on which the two
runs of A differ: a tick whose hashes differ between two runs of the same thing
proves nothing. (Under the fixed step a run repeats however busy the
machine: the map's reads and the high-res text's glyphs are done before
the game goes on, so a texture or a glyph arrives at the same frame in every
run. A tick left out is worth a trace.)
Each tick is one of:
    same          stream, set and picture all match
    same draws    set and picture match, the stream does not: the same draws
                  in another order, giving the same picture
    same picture  only the picture matches: other draws, the same picture
    different     the picture differs (or, without pictures, the set)
and the run fails on a different tick.

compare: two logs (out.log or debug.txt) already written, frame by frame
for the frames both have, or their last held lines (--settled):

    python3 tools/draw_hash.py compare a.log b.log --settled

lists: two draw lists (debug.gpu_draw_list's draw_list command, or
debug.gpu_trace_frame: a frame's draws a line each, with what the renderer
did with each), from two renderers or two builds at one camera spot: the
first draw they differ on, part by part, and how many more do:

    python3 tools/draw_hash.py lists draw-list-opengl.txt draw-list-bgfx.txt

(lines starting with # are a renderer's own notes and are not compared;
--outcome compares only what each renderer did with each draw).

forms and inside: a map whose runs of one build differ from run to run
(bloodgulch: what streams in on its own time changes some draws' vertices)
can't be judged by "two runs agree". forms records, from several runs of
the build before a change (8 or so), every form each tick's frame took:
its draw hash and rd_ hash, a fixture kept in the repository. inside then
requires every tick of a changed build's runs to take one of those forms:

    python3 tools/draw_hash.py forms --map bloodgulch --revision <base> \
        --out tools/tests/draw_hash_forms/bloodgulch.json base-*.log
    python3 tools/draw_hash.py inside tools/tests/draw_hash_forms/bloodgulch.json moved-*.log

Give inside three runs or more of the changed build. It fails on a tick
outside the forms in every run, and when two runs or more have more ticks
outside than a base run left out of the others had (max_outside_per_run,
in the fixture; one run over it alone may be a rarer course). (A base run, too, now and then takes a form no other drew: about
one tick in four runs, and about one run in twenty takes a rarer course
from tick 380 on, so one run's tick outside isn't a verdict.) Either way,
trace the ticks outside (HALO_DRAW_HASH_TRACE) before calling them noise,
and record more base runs if they are. The forms are the base build's: a change elsewhere that
draws differently (a shader, a map's loader) needs them recorded again.

Like tools/renderer_gate.py, run needs HALO_DATA_ROOT_SCRIPT (a script that
makes a data root of links to your maps) and Xvfb on Linux; it never needs
numpy. Documented in docs/renderer-gate.md (Draw hashes).
"""

import argparse
import json
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# (bgfx: the same draws as render_device.h has them, d3d8_bgfx.inl's
# bg_rd_hash_draw)
RD_LINE = re.compile(r"rd hash: frame (\d+) tick -?\d+ draws \d+ clears \d+ stream ([0-9a-f]{16}) set ([0-9a-f]{16})")
LINE = re.compile(r"draw hash: frame (\d+) tick (-?\d+) draws (\d+) clears (\d+) stream ([0-9a-f]{16}) "
                  r"set ([0-9a-f]{16}) picture ([0-9a-f]{16}|-)")


def parse(text):
    """The frames' lines of a log, in order: dicts of frame, tick, draws,
    clears, stream, set, picture (None for "-"), and the frame's rd_ hash
    line's stream and set (bgfx only; None without one)"""
    rd = {int(match.group(1)): (match.group(2), match.group(3)) for match in RD_LINE.finditer(text)}
    frames = []
    for match in LINE.finditer(text):
        frame, tick, draws, clears, stream, draw_set, picture = match.groups()
        rd_stream, rd_set = rd.get(int(frame), (None, None))
        frames.append({"frame": int(frame), "tick": int(tick), "draws": int(draws), "clears": int(clears),
                       "stream": stream, "set": draw_set, "picture": None if picture == "-" else picture,
                       "rd_stream": rd_stream, "rd_set": rd_set})
    return frames


def key(frame):
    return (frame["draws"], frame["clears"], frame["stream"], frame["set"], frame["picture"], frame.get("rd_stream"),
            frame.get("rd_set"))


def settled(frames, still):
    """The last line that came still frames in a row (the view held still
    once its textures arrived), or None"""
    run = 0
    found = None
    for index, frame in enumerate(frames):
        run = run + 1 if index and key(frame) == key(frames[index - 1]) else 1
        if run >= still:
            found = frame
    return found


def verdict(first, second):
    """same, same draws, same picture or different (the module's text)"""
    if first is None or second is None:
        return "no hash"
    pictures = first["picture"] is not None and second["picture"] is not None
    same_picture = pictures and first["picture"] == second["picture"]
    # (the rd_ hashes, where both runs have them, count with the others)
    rd = first.get("rd_set") is not None and second.get("rd_set") is not None
    same_rd_stream = not rd or first["rd_stream"] == second["rd_stream"]
    same_rd_set = not rd or first["rd_set"] == second["rd_set"]
    if (first["stream"] == second["stream"] and first["set"] == second["set"] and same_rd_stream and same_rd_set and
            (same_picture or not pictures)):
        return "same"
    if first["set"] == second["set"] and same_rd_set and (same_picture or not pictures):
        return "same draws"
    if same_picture:
        return "same picture"
    return "different"


def describe(frame):
    if frame is None:
        return "none"
    return (f"draws {frame['draws']} clears {frame['clears']} stream {frame['stream']} set {frame['set']} "
            f"picture {frame['picture'] or '-'} rd {frame.get('rd_stream') or '-'} {frame.get('rd_set') or '-'}")


# ---------- running the game

def by_tick(frames):
    """Each tick's first frame (in a fixed-step run, its only one but for
    the frozen tick's), and the frozen tick's last held line"""
    ticks = {}
    for frame in frames:
        if frame["tick"] > 0:
            ticks.setdefault(frame["tick"], frame)
    return ticks


def compare_ticks(first, second):
    """{verdict: [ticks]} over the ticks both runs drew"""
    one, two = by_tick(first), by_tick(second)
    results = {}
    for tick in sorted(set(one) & set(two)):
        results.setdefault(verdict(one[tick], two[tick]), []).append(tick)
    return results


def play(gate, binary, game_map, label, settings, arguments, renderer="gl"):
    """One fixed-step game on a map up to its frozen tick, and --frozen
    frames more: its lines"""
    folder = arguments.out / "scratch" / f"{label}-{gate.safe(game_map)}"
    environment = dict(settings)
    environment.update({"HALO_DRAW_HASH": "1", "HALO_FIXED_STEP": "1", "HALO_INTERPOLATION": "true"})
    gate.log(f"{label}: {game_map} (tick {arguments.tick})")
    try:
        with gate.Game(binary, game_map, renderer, folder, arguments.size, arguments.tick, environment,
                       arguments.maps_ce, arguments.maps_mcc, arguments.xvfb):
            # (Game has waited for the frozen tick)
            deadline = time.time() + arguments.timeout
            while time.time() < deadline:
                frames = parse((folder / "out.log").read_text(errors="replace"))
                if sum(1 for frame in frames if frame["tick"] == arguments.tick) >= arguments.frozen:
                    break
                time.sleep(1.0)
    finally:
        text = (folder / "out.log").read_text(errors="replace") if (folder / "out.log").exists() else ""
        (arguments.out / f"{label}-{gate.safe(game_map)}.log").write_text(text)
        if not arguments.keep:
            shutil.rmtree(folder, ignore_errors=True)
    return parse(text)


def without(results, ticks):
    """results with these ticks left out"""
    kept = {name: [tick for tick in found if tick not in ticks] for name, found in results.items()}
    return {name: found for name, found in kept.items() if found}


def summary(results):
    return ", ".join(f"{len(ticks)} {name}" for name, ticks in sorted(results.items())) or "no ticks in common"


def ranges(ticks):
    """[3, 4, 5, 9] as 3-5 9"""
    parts, start = [], None
    for index, tick in enumerate(ticks):
        if start is None:
            start = tick
        if index + 1 == len(ticks) or ticks[index + 1] != tick + 1:
            parts.append(str(start) if start == tick else f"{start}-{tick}")
            start = None
    return " ".join(parts)


def command_run(arguments):
    sys.path.insert(0, str(ROOT / "tools"))
    import renderer_gate as gate  # noqa: E402 (its Game)

    arguments.out.mkdir(parents=True, exist_ok=True)
    binary = Path(arguments.binary).resolve()
    binary_b = Path(arguments.b_binary).resolve() if arguments.b_binary else binary
    a = dict(pair.split("=", 1) for pair in arguments.a)
    b = dict(pair.split("=", 1) for pair in arguments.b)
    report = {"a": a, "b": b, "maps": {}}
    worst = 0
    print(f"A: {' '.join(arguments.a) or '(as built)'}   B: {' '.join(arguments.b) or '(as built)'}")
    for game_map in arguments.maps_wanted:
        runs = {}
        try:
            for label in (["a1"] if arguments.repeat else []) + ["a", "b"]:
                runs[label] = play(gate, binary if label != "b" else binary_b, game_map, label,
                                   a if label != "b" else b, arguments, arguments.renderer)
        except (RuntimeError, OSError, ValueError, subprocess.CalledProcessError) as reason:
            print(f"{game_map}: FAILED: {reason}")
            worst = 2
            continue
        entry = {"a_b": compare_ticks(runs["a"], runs["b"]),
                 "frozen": verdict(settled(runs["a"], arguments.still), settled(runs["b"], arguments.still))}
        unrepeatable = []
        if arguments.repeat:
            entry["a_a"] = compare_ticks(runs["a1"], runs["a"])
            entry["frozen_a_a"] = verdict(settled(runs["a1"], arguments.still), settled(runs["a"], arguments.still))
            unrepeatable = sorted(tick for name, ticks in entry["a_a"].items() if name != "same" for tick in ticks)
            entry["a_b"] = without(entry["a_b"], set(unrepeatable))
            entry["unrepeatable"] = unrepeatable
            if entry["frozen_a_a"] != "same":
                entry["frozen"] = f"unrepeatable ({entry['frozen']})"
        report["maps"][game_map] = entry
        print(f"{game_map}: ticks 1-{arguments.tick}: {summary(entry['a_b'])}; frozen: {entry['frozen']}"
              + (f"; {len(unrepeatable)} ticks left out, A twice differs there" if arguments.repeat else ""))
        for name, ticks in sorted(entry["a_b"].items()):
            if name != "same":
                print(f"    {name}: ticks {ranges(ticks)}")
        if unrepeatable:
            print(f"    left out (A twice: {summary(entry['a_a'])}): ticks {ranges(unrepeatable)}")
        if entry["a_b"].get("different") or entry["frozen"] in ("different", "no hash") or not entry["a_b"]:
            worst = max(worst, 1)
    (arguments.out / "results.json").write_text(json.dumps(report, indent=1))
    return worst


# ---------- forms: the set of forms each tick takes over several runs

def form(frame):
    """a tick's frame as one word: its draw hash and its rd_ hash"""
    return "/".join([frame["stream"], frame["set"], frame.get("rd_stream") or "-", frame.get("rd_set") or "-"])


def command_forms(arguments):
    runs = [by_tick(parse(Path(path).read_text(errors="replace"))) for path in arguments.logs]
    ticks = sorted(set.intersection(*[set(run) for run in runs])) if runs else []
    if arguments.ticks:
        ticks = [tick for tick in ticks if tick <= arguments.ticks]
    if not ticks:
        print("forms: the runs have no ticks in common")
        return 1
    forms = {str(tick): sorted({form(run[tick]) for run in runs}) for tick in ticks}
    steady = sum(1 for found in forms.values() if len(found) == 1)
    # (each run left out of the others: how many of its ticks fall outside
    # their forms. The most a run may have outside is the largest of these
    # but for runs that took a course no other run took, --lone of them)
    left_out = sorted(sum(1 for tick in ticks if form(run[tick]) not in
                          {form(other[tick]) for other in runs[:index] + runs[index + 1:]})
                      for index, run in enumerate(runs))
    most = left_out[-1 - arguments.lone] if len(left_out) > arguments.lone else 0
    fixture = {"map": arguments.map, "revision": arguments.revision, "runs": len(runs),
               "settings": "bgfx, debug.fixed_step, display.interpolation, 640x480",
               "steady": steady, "left_out": left_out, "max_outside_per_run": most, "forms": forms}
    Path(arguments.out).parent.mkdir(parents=True, exist_ok=True)
    # (a tick a line)
    lines = [f'  "{tick}": {json.dumps(forms[str(tick)])}' for tick in ticks]
    head = json.dumps({name: value for name, value in fixture.items() if name != "forms"}, sort_keys=True)
    Path(arguments.out).write_text(head[:-1] + ', "forms": {\n' + ",\n".join(lines) + "\n}}\n")
    counts = {}
    for found in forms.values():
        counts[len(found)] = counts.get(len(found), 0) + 1
    print(f"forms: {arguments.map}, {len(runs)} runs, ticks 1-{ticks[-1]}: {steady} steady; "
          f"forms per tick: {', '.join(f'{count} with {number}' for number, count in sorted(counts.items()))}; "
          f"left out one at a time, ticks outside: {left_out}; the most a run may have: {most}")
    return 0


def inside(fixture, frames):
    """the ticks of one run outside the fixture's forms (draw hash or rd_
    hash), and the ticks it has in common with it"""
    run = by_tick(frames)
    common = [tick for tick in sorted(run) if str(tick) in fixture["forms"]]
    outside = [tick for tick in common if form(run[tick]) not in fixture["forms"][str(tick)]]
    return outside, common


def command_inside(arguments):
    """each run's ticks outside the forms. It fails on a tick outside in
    every run given, and when two runs or more have more ticks outside than
    a base run left out of the others had (the fixture's
    max_outside_per_run): a change seen only on draws that vary from run to
    run lands on other ticks in each run, which the first rule misses. (One
    run over it alone is let pass: a run now and then takes a rarer course
    no base run took, which puts it far over)"""
    fixture = json.loads(Path(arguments.fixture).read_text())
    most = fixture.get("max_outside_per_run", 0)
    everywhere, too_many = None, []
    for path in arguments.logs:
        outside, common = inside(fixture, parse(Path(path).read_text(errors="replace")))
        if not common:
            print(f"{path}: no ticks in common with the forms")
            return 1
        print(f"{path}: {len(common)} ticks, {len(outside)} outside the forms of {fixture['runs']} base runs"
              + (f": ticks {ranges(outside)}" if outside else ""))
        everywhere = set(outside) if everywhere is None else everywhere & set(outside)
        if len(outside) > most:
            too_many.append(path)
    worst = 0
    if len(arguments.logs) < arguments.runs:
        print(f"inside: give {arguments.runs} runs or more of the changed build (one run's rare forms aren't a verdict)")
        worst = 1
    if everywhere:
        print(f"inside: OUTSIDE in every run: ticks {ranges(sorted(everywhere))} (trace them)")
        worst = 1
    if len(too_many) >= 2:
        print(f"inside: MORE THAN {most} ticks outside (the most a base run had) in {', '.join(too_many)} "
              "(trace them)")
        worst = 1
    elif too_many:
        print(f"inside: one run over {most} ticks outside, {too_many[0]}: a rarer course, as base runs take "
              f"now and then ({fixture.get('left_out', [])[-3:]} for the base runs most outside); trace it")
    if not worst:
        print(f"inside: every tick is one of the forms in at least one of {len(arguments.logs)} runs, "
              f"and no two runs have more than {most} outside")
    return worst


def command_compare(arguments):
    first = parse(Path(arguments.first).read_text(errors="replace"))
    second = parse(Path(arguments.second).read_text(errors="replace"))
    if arguments.settled:
        one, two = settled(first, arguments.still), settled(second, arguments.still)
        result = verdict(one, two)
        print(f"{result}\n  A {describe(one)}\n  B {describe(two)}")
        return 0 if result not in ("different", "no hash") else 1
    by_frame = {frame["frame"]: frame for frame in second}
    counts = {}
    for frame in first:
        other = by_frame.get(frame["frame"])
        if other is None:
            continue
        result = verdict(frame, other)
        counts[result] = counts.get(result, 0) + 1
        if result != "same" and arguments.verbose:
            print(f"frame {frame['frame']} (tick {frame['tick']}): {result}")
    print(", ".join(f"{count} frames {result}" for result, count in sorted(counts.items())) or "no frames in common")
    return 0 if not counts.get("different") and counts else 1


def read_draw_list(path):
    """a draw list's operations (its # notes left out)"""
    lines = Path(path).read_text(errors="replace").splitlines()
    return [line for line in lines if line.strip() and not line.startswith("#")]


def split_outcome(line):
    """a draw list line's description and what the renderer did"""
    description, _, outcome = line.partition(" -> ")
    return description, outcome


def command_lists(arguments):
    first, second = read_draw_list(arguments.first), read_draw_list(arguments.second)
    print(f"{arguments.first}: {len(first)} operations, {sum('-> skipped' in line for line in first)} left out")
    print(f"{arguments.second}: {len(second)} operations, {sum('-> skipped' in line for line in second)} left out")

    def key(line):
        return split_outcome(line)[1] if arguments.outcome else line

    differing = [index for index in range(min(len(first), len(second))) if key(first[index]) != key(second[index])]
    if not differing and len(first) == len(second):
        print("the same draws, drawn the same way")
        return 0
    if differing:
        index = differing[0]
        print(f"first difference: operation {index}")
        print(f"  < {first[index]}")
        print(f"  > {second[index]}")
        words_first, words_second = split_outcome(first[index])[0].split(), split_outcome(second[index])[0].split()
        parts = [f"{a} / {b}" for a, b in zip(words_first, words_second) if a != b]
        if len(words_first) != len(words_second):
            parts.append(f"{len(words_first)} / {len(words_second)} words")
        outcomes = split_outcome(first[index])[1], split_outcome(second[index])[1]
        if outcomes[0] != outcomes[1]:
            parts.append(f"{outcomes[0]} / {outcomes[1]}")
        print("  differs in: " + "; ".join(parts))
        print(f"{len(differing)} operations differ in all")
    if len(first) != len(second):
        print(f"one list is longer: {len(first)} against {len(second)} operations")
    return 1


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    run = commands.add_parser("run", help="run a build with settings A and B and compare each tick's hashes")
    run.add_argument("binary")
    run.add_argument("--out", type=Path, required=True)
    run.add_argument("--a", action="append", default=[], metavar="NAME=VALUE")
    run.add_argument("--b", action="append", default=[], metavar="NAME=VALUE")
    run.add_argument("--map", action="append", dest="maps_wanted", required=True,
                     help="a map as init.txt names it (repeatable)")
    run.add_argument("--maps-ce")
    run.add_argument("--maps-mcc")
    run.add_argument("--b-binary", help="B is this other build (the one before a change, say) rather than the same one")
    run.add_argument("--renderer", choices=("gl", "bgfx"), default="gl",
                     help="the renderer both play on (bgfx: no picture hash, the rd_ hash instead)")
    run.add_argument("--xvfb", help="an Xvfb display to start for each game (:96)")
    run.add_argument("--size", default="1280x720")
    run.add_argument("--tick", type=int, default=300, help="the tick the game stops at")
    run.add_argument("--frozen", type=int, default=30, help="frames drawn at the frozen tick")
    run.add_argument("--still", type=int, default=6, help="the frozen tick's line held this many frames")
    run.add_argument("--timeout", type=float, default=300.0)
    run.add_argument("--repeat", action="store_true", help="run A once more, and leave out the ticks the two runs of A differ on")
    run.add_argument("--keep", action="store_true")
    compare = commands.add_parser("compare", help="compare two logs' draw hashes")
    compare.add_argument("first")
    compare.add_argument("second")
    compare.add_argument("--settled", action="store_true", help="each log's last held line, not frame by frame")
    compare.add_argument("--still", type=int, default=6)
    compare.add_argument("--verbose", action="store_true")
    lists = commands.add_parser("lists", help="the first draw two draw lists differ on")
    lists.add_argument("first")
    lists.add_argument("second")
    lists.add_argument("--outcome", action="store_true", help="compare only what each renderer did with each draw")
    forms = commands.add_parser("forms", help="record each tick's forms over several runs of one build")
    forms.add_argument("logs", nargs="+")
    forms.add_argument("--out", required=True, help="the fixture to write")
    forms.add_argument("--map", required=True)
    forms.add_argument("--revision", required=True, help="the revision the runs were built from")
    forms.add_argument("--ticks", type=int, help="only ticks up to this one")
    forms.add_argument("--lone", type=int, default=0,
                       help="runs that took a course no other run took, left out of the most a run may have outside")
    inside_parser = commands.add_parser("inside", help="check that each tick of runs is one of a fixture's forms")
    inside_parser.add_argument("fixture")
    inside_parser.add_argument("logs", nargs="+")
    inside_parser.add_argument("--runs", type=int, default=3, help="the fewest runs of the changed build (3)")
    arguments = parser.parse_args()
    if arguments.command == "forms":
        return command_forms(arguments)
    if arguments.command == "inside":
        return command_inside(arguments)
    if arguments.command == "run":
        return command_run(arguments)
    if arguments.command == "lists":
        return command_lists(arguments)
    return command_compare(arguments)


if __name__ == "__main__":
    sys.exit(main())
