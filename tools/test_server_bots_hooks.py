#!/usr/bin/env python3
"""A dedicated server's bots module's hooks (port/linux/include/server_bots_hooks.h):
nothing without the module.

- each macro has its twin without HALO_SERVER_BOTS (empty, or the engine's
  own value);
- every hook closes on the line it opens on, so no unit's lines move;
- the units' own additions for the module (accessors at their ends) are
  behind the define;
- SERVER_BOTS and SERVER_BOTS_ELSE expand as they should, with and without
  the define, and __LINE__ stays put (when a C compiler is at hand).

    python3 tools/test_server_bots_hooks.py
"""

import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HEADER = ROOT / "port/linux/include/server_bots_hooks.h"
FOLDERS = ("source", "port/common", "port/linux/game", "port/linux/src", "port/linux/host")
HOOK = re.compile(r"\bSERVER_BOTS(_ELSE)?\(")


def balanced_on_line(line: str, start: int) -> bool:
    depth = 0
    for character in line[start:]:
        if character == "(":
            depth += 1
        elif character == ")":
            depth -= 1
            if depth == 0:
                return True
    return False


def main() -> int:
    problems = []
    text = HEADER.read_text(encoding="utf-8")
    for macro in ("SERVER_BOTS(...)", "SERVER_BOTS_ELSE(with_bots, without)"):
        if text.count(f"#define {macro}") != 2:
            problems.append(f"{HEADER.name}: {macro} needs a definition with the module and one without")
    if "(without)" not in text:
        problems.append(f"{HEADER.name}: SERVER_BOTS_ELSE without the module is its second argument")
    if '#include "server_bots_hooks.h"' not in (ROOT / "port/linux/include/halo_port_limits.h").read_text():
        problems.append("halo_port_limits.h does not read server_bots_hooks.h: not every build sees the hooks")
    hooks = 0
    for folder in FOLDERS:
        for path in sorted((ROOT / folder).rglob("*.[ch]")):
            if path == HEADER:
                continue
            lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
            for number, line in enumerate(lines, 1):
                for match in HOOK.finditer(line):
                    if line.lstrip().startswith(("/*", "*", "//")):
                        continue
                    hooks += 1
                    if not balanced_on_line(line, match.end() - 1):
                        problems.append(f"{path.relative_to(ROOT)}:{number}: a hook that does not close on its line")
            # (an addition for the module: behind the define)
            source = "\n".join(lines)
            for name in ("ctf_bot_flag", "king_bot_hill", "chat_virtual_player_say"):
                for match in re.finditer(rf"^\w[\w ]*\b{name}\(", source, re.M):
                    before = source[:match.start()]
                    if before.rfind("#ifdef HALO_SERVER_BOTS") < 0 and before.rfind("#if defined(HALO_SERVER_BOTS)") < 0:
                        problems.append(f"{path.relative_to(ROOT)}: {name} is not behind HALO_SERVER_BOTS")
    if not hooks:
        problems.append("no hooks found")
    compiler = shutil.which("clang") or shutil.which("cc")
    if compiler:
        with tempfile.TemporaryDirectory() as directory:
            probe = Path(directory) / "probe.c"
            probe.write_text('#include "server_bots_hooks.h"\n'
                             'int a(void) { int x = 1; SERVER_BOTS(x = 2;) return x; }\n'
                             'int b(void) { return SERVER_BOTS_ELSE(7, 3); }\n'
                             'int line(void) { SERVER_BOTS(int unused = 0; (void)unused;) return __LINE__; }\n')
            for define, want in (([], ("x = 1; return x;", "(3)", "return 4;")),
                                 (["-DHALO_SERVER_BOTS=1"], ("x = 2;", "(7)", "return 4;"))):
                result = subprocess.run([compiler, "-E", "-P", f"-I{HEADER.parent}", *define, str(probe)],
                                        capture_output=True, text=True)
                out = " ".join(result.stdout.split())
                for piece in want:
                    if piece.replace(" ", "") not in out.replace(" ", ""):
                        problems.append(f"expanded {'with' if define else 'without'} the module: {piece!r} not in {out!r}")
    for problem in problems:
        print(problem)
    print(f"{hooks} hooks: {'ok' if not problems else f'{len(problems)} problems'}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
