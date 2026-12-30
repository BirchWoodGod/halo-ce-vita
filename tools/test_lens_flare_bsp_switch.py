"""A structure BSP switched to has other lens flare markers at the old BSP's
marker indices, and what the markers keep from frame to frame (how visible
each was, its visibility test slot) is by index: a marker lit in the old BSP
could be drawn through a wall of the new one until its own tests came back.
When a frame starts in another BSP than the last one drawn, that is dropped
(source/rasterizer/rasterizer_lights.c: lens_flare_markers_follow_structure_bsp),
after the last frame's tests are read, so nothing of the old BSP's is written
after it."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIGHTS = (ROOT / "source" / "rasterizer" / "rasterizer_lights.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def test_a_new_bsps_markers_start_unseen():
    follow = function(LIGHTS, "lens_flare_markers_follow_structure_bsp")
    assert "if (lens_flare_markers_structure_bsp_index == global_structure_bsp_index)\n\t\treturn;" in follow
    for line in ("memset(local_lens_flare_occlusion_test_results2, 0,", "memset(lens_flare_test_slots, 0,",
                 "memset(lens_flare_test_buckets, 0,", "lens_flare_test_cursor = 0;",
                 "memset(lens_flare_marker_cache, 0,"):
        assert line in follow, line
    # after the last frame's results are read into the markers' rows
    frame = function(LIGHTS, "rasterizer_lights_begin_for_new_frame")
    assert frame.index("local_lens_flare_count= 0;") < frame.index("lens_flare_markers_follow_structure_bsp();")
    # a new map starts its markers over, whatever BSP it starts in
    assert "lens_flare_markers_structure_bsp_index = NONE;" in function(LIGHTS, "rasterizer_lights_reset_for_new_map")
