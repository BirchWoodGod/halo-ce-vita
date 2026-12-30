"""Halo 2's crouch latch (h2_spec_play.c, CROUCH_LATCH).

Halo 2's rule (read in Kirk's Halo 2 decompilation, the pad's read; our own
code): the frame the crouch button goes down, the player crouches only in
the air or with the movement stick less than half way out; while it is held
the crouch stays as that frame left it; let go, he stands. The keyboard's
crouch key keeps Halo PC's rule (crouches at any speed).

The rule is compiled from the source and stepped frame by frame.
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SPEC_PLAY = ROOT / "port" / "linux" / "game" / "halo2" / "h2_spec_play.c"
PLAYER_CONTROL = ROOT / "source" / "game" / "player_control.c"


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
typedef int boolean;
typedef float real;
#define TRUE 1
#define FALSE 0
@FUNCTIONS@
/* frames: button down, airborne, stick length squared */
static void run(char const *name, int count, boolean const *down, boolean const *air, real const *stick)
{
	boolean held = FALSE, was = FALSE;
	int i;

	printf("%s", name);
	for (i = 0; i < count; i++)
		printf(" %d", h2_spec_crouch_latch_rule(&held, &was, down[i], air[i], stick[i]));
	printf("\n");
}
int main(void)
{
	/* pressed standing, then the stick pushed all the way: crouched throughout */
	{ boolean d[] = { 1, 1, 1, 1, 0 }, a[] = { 0, 0, 0, 0, 0 }; real s[] = { 0.0f, 0.5f, 1.0f, 1.0f, 1.0f };
	  run("still", 5, d, a, s); }
	/* pressed at a full run: no crouch while held, even once the stick is let go */
	{ boolean d[] = { 1, 1, 1, 0, 1 }, a[] = { 0, 0, 0, 0, 0 }; real s[] = { 1.0f, 1.0f, 0.0f, 0.0f, 0.0f };
	  run("running", 5, d, a, s); }
	/* just under and just over half way (length 0.49 and 0.51) */
	{ boolean d[] = { 1, 0, 1 }, a[] = { 0, 0, 0 }; real s[] = { 0.2401f, 0.0f, 0.2601f };
	  run("half", 3, d, a, s); }
	/* pressed in the air at a full stick: crouched (the crouch jump) */
	{ boolean d[] = { 1, 1 }, a[] = { 1, 0 }; real s[] = { 1.0f, 1.0f };
	  run("air", 2, d, a, s); }
	return 0;
}
"""


@pytest.fixture(scope="module")
def lines(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    text = SPEC_PLAY.read_text(encoding="latin-1")
    source = HARNESS.replace("@FUNCTIONS@", function(text, "h2_spec_crouch_latch_rule"))
    folder = tmp_path_factory.mktemp("crouch_latch")
    (folder / "test.c").write_text(source, encoding="utf-8")
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-o", str(folder / "test"), str(folder / "test.c")], check=True)
    return subprocess.run([str(folder / "test")], check=True, capture_output=True, text=True).stdout.splitlines()


def test_a_crouch_pressed_standing_holds_at_a_full_stick(lines):
    assert "still 1 1 1 1 0" in lines


def test_a_crouch_pressed_at_a_run_waits_for_a_new_press(lines):
    assert "running 0 0 0 0 1" in lines


def test_half_way_is_the_edge(lines):
    assert "half 1 0 0" in lines


def test_in_the_air_it_crouches_at_any_stick(lines):
    assert "air 1 1" in lines


def test_the_hook_follows_the_engine_crouch_bit_and_keeps_the_keyboard():
    text = PLAYER_CONTROL.read_text(encoding="latin-1")
    hook = text.index("h2_spec_crouch_latch(local_player_index")
    line = text[text.rfind("\n", 0, hook):text.find("\n", hook)]
    assert "HALO2(" in line and "input_abstraction_port_crouch(gamepad_index)" in line
    spec = SPEC_PLAY.read_text(encoding="latin-1")
    latch = function(spec, "h2_spec_crouch_latch")
    assert "if (keyboard)\n\t\treturn crouch;" in latch
    assert 'spec_switch("CROUCH_LATCH", 1)' in spec
