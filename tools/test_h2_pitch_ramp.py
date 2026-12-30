"""Halo 2's pitch ramp (h2_spec_play.c, PITCH_RAMP).

Halo 2 (read in Kirk's Halo 2 decompilation, the pad's read; our own code)
ramps the look's pitch the way it ramps the yaw: held at or past the
globals' pegging threshold, the rate grows from the default by the pitch
acceleration scale over the pitch acceleration time (the globals' 0x54 and
0x58: 0.8 s and x2.5 on the Xbox's and MCC's maps), and drops back under the
threshold. Measured in this engine on Lockout: full pitch stick 2.0 degrees
an update growing to 5.0, where it stayed at 2.0 before.

The scale is compiled from the source and stepped at 30 and 144 frames a
second.
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SPEC_PLAY = ROOT / "port" / "linux" / "game" / "halo2" / "h2_spec_play.c"
BIPED = ROOT / "port" / "linux" / "game" / "halo2" / "h2_biped.c"
PLAYER_CONTROL = ROOT / "source" / "game" / "player_control.c"


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
typedef float real;
@FUNCTIONS@
static void run(char const *name, real fps, real stick, real seconds)
{
	real held = 0.0f, scale = 1.0f, t;

	for (t = 0.0f; t < seconds; t += 1.0f / fps)
		scale = h2_spec_pitch_ramp_scale(&held, stick, 1.0f / fps, 0.85f, 0.8f, 2.5f);
	printf("%s %.3f\n", name, scale);
}
int main(void)
{
	real held = 0.5f;

	run("start", 30.0f, 1.0f, 0.001f);
	run("half30", 30.0f, 1.0f, 0.41f);
	run("half144", 144.0f, 1.0f, 0.41f);
	run("full", 30.0f, -1.0f, 2.0f);
	run("under", 30.0f, 0.84f, 2.0f);
	printf("reset %.3f %.3f\n", h2_spec_pitch_ramp_scale(&held, 0.5f, 1.0f / 30.0f, 0.85f, 0.8f, 2.5f), held);
	held = 0.5f;
	printf("none %.3f\n", h2_spec_pitch_ramp_scale(&held, 1.0f, 1.0f / 30.0f, 0.85f, 0.8f, 1.0f));
	return 0;
}
"""


@pytest.fixture(scope="module")
def lines(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    text = SPEC_PLAY.read_text(encoding="latin-1")
    source = HARNESS.replace("@FUNCTIONS@", function(text, "h2_spec_pitch_ramp_scale"))
    folder = tmp_path_factory.mktemp("pitch_ramp")
    (folder / "test.c").write_text(source, encoding="utf-8")
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-o", str(folder / "test"), str(folder / "test.c")], check=True)
    out = subprocess.run([str(folder / "test")], check=True, capture_output=True, text=True).stdout.split("\n")
    return dict((line.split(" ", 1)[0], line.split(" ", 1)[1]) for line in out if line)


def test_it_starts_at_the_default(lines):
    assert float(lines["start"]) == pytest.approx(1.0)


def test_half_way_through_its_time_at_any_frame_rate(lines):
    assert float(lines["half30"]) == pytest.approx(1.75, abs=0.06)
    assert float(lines["half144"]) == pytest.approx(1.75, abs=0.03)


def test_it_tops_out_at_the_scale_either_way(lines):
    assert float(lines["full"]) == pytest.approx(2.5)


def test_under_the_threshold_nothing_and_the_time_restarts(lines):
    assert float(lines["under"]) == pytest.approx(1.0)
    assert lines["reset"] == "1.000 0.000"
    assert float(lines["none"]) == pytest.approx(1.0)


def test_the_globals_pitch_fields_and_the_hook():
    biped = BIPED.read_text(encoding="latin-1")
    assert "p->look_unused[0] = readf(g + 0x54)" in biped and "p->look_unused[1] = readf(g + 0x58)" in biped
    control = PLAYER_CONTROL.read_text(encoding="latin-1")
    hook = control.index("h2_spec_look_pitch_ramp(local_player_index, clamped_pitch")
    # (after the engine's own yaw ramp, before the Halo 2 foot look and aim assist)
    assert control.index("control->look_acceleration_time = 0.f;") < hook < control.index("local_player_aim_assist(", hook)
    line = control[control.rfind("\n", 0, hook):control.find("\n", hook)]
    assert "HALO2(" in line
    assert 'spec_switch("PITCH_RAMP", 1)' in SPEC_PLAY.read_text(encoding="latin-1")
