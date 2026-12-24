"""A split screen game stopped on the Xbox's fatal error "screen effects
can't use convolution when main_get_window_count>1" when a script set a
blurred cinematic screen effect, or a co-op client's effect came on a tick
before its cutscene went to one window. With more than one window the effect
is now drawn from a copy without its blur and video effect; one window is as
before (source/rasterizer/rasterizer_cinematics.c)."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CINEMATICS = (ROOT / "source" / "rasterizer" / "rasterizer_cinematics.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def test_split_screen_draws_the_effect_without_its_blur():
    body = function(CINEMATICS, "rasterizer_screen_effect_get_cinematic_parameters")
    assert "system_exit" not in body and "FATAL_ERROR" not in body
    assert "if (main_get_window_count() > 1)\n\t\t\t{\n\t\t\t\tblur_dropped = TRUE;" in body
    copy = body[body.index("if (blur_dropped)"):]
    for line in ("split_screen_parameters = *parameters;", "split_screen_parameters.convolution_radius = 0.0f;",
                 "split_screen_parameters.convolution_type = 0;",
                 "split_screen_parameters.convolution_extra_passes = 0;",
                 "split_screen_parameters.video_on = FALSE;", "return &split_screen_parameters;"):
        assert line in copy, line
    # the copy, never the effect the scripts set
    assert "parameters->video_on" not in copy
