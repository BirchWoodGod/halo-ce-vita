"""The cuts a script's camera commands mark for the frames between ticks (camera_scripting.c's script entry points and
scripted_camera_mark_cut): a camera point with no transition is a cut, one with a transition is not, nor is one the
observer still glides to (a camera point relative to an object, or the player's camera after camera_control false,
while a transition runs); a co-op client's camera, set each tick with scripted_camera_set_camera_point_relative,
never is."""

import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from harness import CHECK_FAILED, build, enum_with, function, mutated, read, run, structure  # noqa: E402

CASES = ["coop-client", "script-cut", "script-transition", "relative-during-transition", "control"]

SCRIPTING = "source/camera/camera_scripting.c"

# a fault in the marking and the case that must catch it
NEGATIVE_CONTROLS = {
    # cuts marked where the camera is set, as co-op clients' and the editor's cameras are too
    "marked-by-every-set": ((SCRIPTING, "scripted_camera_set_camera_point_relative",
                             "\tdirector_update(0.f);", "\trender_interpolation_camera_cut(0);\n\tdirector_update(0.f);"),
                            "coop-client"),
    # a zero-time command taken for a cut although the observer keeps a running transition
    "settled-ignored": ((SCRIPTING, "scripted_camera_mark_cut", "(!when_settled ||", "(TRUE ||"),
                        "relative-during-transition"),
    "control-false-unsettled": ((SCRIPTING, "scripted_camera_control_from_script",
                                 "scripted_camera_mark_cut(TRUE);", "scripted_camera_mark_cut(FALSE);"), "control"),
    # camera_set's cuts not marked
    "set-unmarked": ((SCRIPTING, "scripted_camera_set_from_script",
                      "\t\tscripted_camera_mark_cut(TRUE);", "\t\t(void)0;"), "script-cut"),
}


def generated(fault=None):
    scripting = read(SCRIPTING)
    observer_header = read("source/camera/observer.h")
    observer = read("source/camera/observer.c")
    config = "\n".join([
        enum_with(observer_header, "_observer_command_valid_bit"),
        enum_with(observer_header, "_observer_command_parameter_focus_position"),
        enum_with(observer_header, "_observer_time_valid_bit"),
        structure(observer_header, "observer_command"),
        enum_with(scripting, "_camera_script_mode_point"),
        structure(scripting, "scripted_camera_globals"),
    ]) + "\n"
    code = []
    for path, source, names in (
            (SCRIPTING, scripting, ("scripted_camera_enable", "scripted_camera_set",
                                    "scripted_camera_set_camera_point_relative", "scripted_camera_mark_cut",
                                    "scripted_camera_control_from_script", "scripted_camera_set_from_script",
                                    "scripted_camera_set_absolute_from_script")),
            ("source/camera/observer.c", observer, ("observer_update_command", "observer_command_has_finished"))):
        for name in names:
            text = function(source, name)
            if fault and fault[0] == path and fault[1] == name:
                text = mutated(text, fault[2], fault[3])
            code.append(text)
    return (("config.inc", config), ("under_test.inc", "\n\n".join(code) + "\n"))


@pytest.mark.parametrize("case", CASES)
def test_case(case):
    status, output = run(build("camera_script_cuts", generated()), case)
    assert status == 0, output


@pytest.mark.parametrize("control", NEGATIVE_CONTROLS)
def test_negative_control(control):
    fault, case = NEGATIVE_CONTROLS[control]
    status, output = run(build("camera_script_cuts", generated(fault)), case)
    assert status == CHECK_FAILED, f"a fault ({control}) passed '{case}': the test cannot see it"
