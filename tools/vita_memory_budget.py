#!/usr/bin/env python3
"""Each Vita program's static memory against its last device-good build.

    python3 tools/vita_memory_budget.py h3=build/vita/warthog.elf [h2=... ce=...] [--baseline-elf h3=OLD.elf] [--log h3=halo.log]

The program's .text, .data and .bss (arm-vita-eabi-size, VITASDK) against tools/vita_memory_baseline.json: all of it is
user RAM from the program's start, so a table grown in the shared code is memory the game no longer has - and Vita3K,
whose memory is the PC's, does not show it. Fails (exit 1) when data + bss grew by more than --margin-kb (1024) or
text by more than --text-margin-kb (1024). With --baseline-elf, the symbols that grew most (nm); with --log, the free
user RAM a run logged at "renderer up" against the baseline's.
"""
import argparse
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOOL = os.path.join(os.environ.get("VITASDK", "/usr/local/vitasdk"), "bin", "arm-vita-eabi-")


def sections(elf):
    out = subprocess.run([TOOL + "size", elf], capture_output=True, text=True, check=True).stdout.splitlines()[1].split()
    return {"text": int(out[0]), "data": int(out[1]), "bss": int(out[2])}


def symbols(elf):
    found = {}
    for line in subprocess.run([TOOL + "nm", "-S", elf], capture_output=True, text=True).stdout.splitlines():
        parts = line.split()
        if len(parts) == 4 and parts[2] in "bBdD" and parts[3] != "_stack":
            # (a function's static, name.NNNNN: its number changes from build to build)
            name = re.sub(r"\.\d+$", "", parts[3])
            found[name] = found.get(name, 0) + int(parts[1], 16)
    return found


def pairs(values):
    return dict(v.split("=", 1) for v in values or [])


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("programs", nargs="+", help="PROGRAM=ELF (h3, h2, ce)")
    parser.add_argument("--baseline", default=os.path.join(ROOT, "tools", "vita_memory_baseline.json"))
    parser.add_argument("--baseline-elf", action="append", help="PROGRAM=ELF of the baseline build, for the growers")
    parser.add_argument("--log", action="append", help="PROGRAM=halo.log of a run, for its free user RAM at renderer up")
    parser.add_argument("--margin-kb", type=int, default=1024)
    parser.add_argument("--text-margin-kb", type=int, default=1024)
    args = parser.parse_args()
    baseline = json.load(open(args.baseline, encoding="utf-8"))
    old_elves, logs = pairs(args.baseline_elf), pairs(args.log)
    failed = False
    for program, elf in pairs(args.programs).items():
        base = baseline[program]
        now = sections(elf)
        static = now["data"] + now["bss"] - base["data"] - base["bss"]
        text = now["text"] - base["text"]
        over = static > args.margin_kb * 1024 or text > args.text_margin_kb * 1024
        failed |= over
        print(f"{program}: data+bss {now['data'] + now['bss']:,} ({static / 1048576:+.2f} MB), text {now['text']:,} "
              f"({text / 1048576:+.2f} MB) against {base['build']}: {'OVER the margin' if over else 'within the margin'}")
        if program in old_elves:
            old, new = symbols(old_elves[program]), symbols(elf)
            grown = sorted(((new.get(k, 0) - old.get(k, 0), k) for k in set(old) | set(new)), reverse=True)
            for delta, name in grown[:15]:
                if delta > 16384:
                    print(f"    {delta / 1024:+9.0f} KB  {name}")
        if program in logs and base.get("renderer_up_free_user_kb"):
            text_log = open(logs[program], errors="replace").read()
            m = re.search(r"free memory with the renderer up: user (\d+) KB", text_log)
            if m:
                print(f"    free user at renderer up: {m.group(1)} KB (baseline {base['renderer_up_free_user_kb']} KB; "
                      f"Vita3K's figure is the PC's, a device run's is the Vita's)")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
