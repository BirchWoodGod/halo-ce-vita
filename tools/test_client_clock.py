"""The host's speed-hack check (port/linux/game/network_distributed.c,
distributed_client_clock_fast): a client whose ticks go by faster than
time, and ahead of the host's, is a speed hack, but an original Xbox's
ticks follow its own frames, and a PAL console (50 Hz) runs a 60 Hz game's
timing at exactly 60/50 of time. Two of our own Xbox testers were banned for
that 1.20; the real cases seen (1.96 and 27.6 times) must still be caught,
on any platform. The check, its constants taken from the source, compiled
with stand-ins and run here.

    python3 -m pytest tools/test_client_clock.py
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = (ROOT / "port" / "linux" / "game" / "network_distributed.c").read_text(encoding="utf-8")


def function(name):
    match = re.search(r"^static boolean " + name + r"\([^;{]*?\)\s*\n\{", SOURCE, re.M | re.S)
    assert match, name
    return SOURCE[match.start():SOURCE.index("\n}\n", match.end()) + 3]


def define(name):
    match = re.search(r"^#define " + name + r" (.+)$", SOURCE, re.M)
    assert match, name
    return f"#define {name} {match.group(1)}\n"


PROGRAM = r"""
#include <stdio.h>
typedef int boolean;
typedef float real;
#define TRUE 1
#define FALSE 0
""" + "".join(define(name) for name in ("CLIENT_CLOCK_FAST_RATE", "CLIENT_CLOCK_XBOX_RATE",
                                        "CLIENT_CLOCK_AHEAD_TICKS")) + function("distributed_client_clock_fast") + r"""
int main(void)
{
	/* rate, ticks ahead, an original Xbox's */
	static struct { real rate; long ahead; boolean original_xbox; boolean fast; } const cases[] =
	{
		/* a PAL Xbox at 60/50, a minute in: no hack */
		{ 1.20f, 1800, TRUE, FALSE },
		{ 1.20f, 60, TRUE, FALSE },
		/* ... with a little jitter over a window */
		{ 1.29f, 120, TRUE, FALSE },
		/* the real ones: on an Xbox, and anywhere else */
		{ 1.96f, 120, TRUE, TRUE },
		{ 27.6f, 4000, TRUE, TRUE },
		{ 1.96f, 120, FALSE, TRUE },
		{ 27.6f, 4000, FALSE, TRUE },
		/* any other platform at 1.20 still is */
		{ 1.20f, 60, FALSE, TRUE },
		/* as fast as time, or not ahead */
		{ 1.00f, 120, FALSE, FALSE },
		{ 1.05f, 120, FALSE, FALSE },
		{ 2.00f, 10, FALSE, FALSE },
		{ 2.00f, 10, TRUE, FALSE },
	};
	int index, failures = 0;

	for (index = 0; index < (int)(sizeof(cases) / sizeof(cases[0])); index++)
	{
		boolean fast = distributed_client_clock_fast(cases[index].rate, cases[index].ahead, cases[index].original_xbox);

		if (!fast != !cases[index].fast)
		{
			printf("FAIL rate %.2f ahead %ld xbox %d: %s\n", cases[index].rate, cases[index].ahead, cases[index].original_xbox,
				fast ? "fast" : "not fast");
			failures++;
		}
	}
	printf("%d failures\n", failures);
	return failures != 0;
}
"""


def test_client_clock(tmp_path):
    cc = shutil.which("cc") or shutil.which("clang") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    source = tmp_path / "client_clock.c"
    source.write_text(PROGRAM, encoding="utf-8")
    binary = tmp_path / "client_clock"
    build = subprocess.run([cc, "-std=c99", "-Wall", "-Werror", str(source), "-o", str(binary)],
                           capture_output=True, text=True)
    assert build.returncode == 0, build.stderr
    run = subprocess.run([str(binary)], capture_output=True, text=True)
    assert run.returncode == 0, run.stdout
