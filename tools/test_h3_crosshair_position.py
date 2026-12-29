"""display.crosshair_position on a Halo 3 level (#3855).

A Halo 3 level draws its own lowered reticle (its camera turned up over the
aim, zoomed too: port/linux/game/halo2/h3_frame.c). "lowered" moved its view
a second time - the reticle off the aim - and the view jumped back as a zoom
began. source/main/main.c's first_person_aim_offset now gives 0 on a Halo 3
level, in a HALO2() hook that asks the mode (a build without the modes is as
before).

These read the source."""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MAIN = (ROOT / "source/main/main.c").read_text(encoding="latin-1")


def test_halo3_keeps_its_own_reticle():
    start = MAIN.index("real first_person_aim_offset(")
    body = MAIN[start:MAIN.index("\n}\n", start)]
    hook = "HALO2(if (__extension__ ({ boolean halo3_mode_active(void); halo3_mode_active(); })) return 0.0f;)"
    assert hook in body
    # (asked before the view's bounds are read)
    assert body.index(hook) < body.index("viewport_middle = (viewport_bounds->y0")


HALO2 = ROOT / "port/linux/game/halo2"
FRAME = (HALO2 / "h3_frame.c").read_text(encoding="latin-1")
ZOOM = (HALO2 / "hud1_zoom.c").read_text(encoding="latin-1")


def test_halo3_zoom_keeps_the_unzoomed_aim():
    # Halo 3 puts the aim the same share of the half height under the middle
    # at every field of view (observer.cpp observer_result_compute_parameters,
    # chud_draw.cpp's crosshair anchor). A zoom took 7/32 while the unzoomed
    # view had 0.224, so the reticle moved as a zoom began (#3855).
    assert "HUD1_H3_AIM_K" not in ZOOM
    start = ZOOM.index("boolean hud1_zoom_view(")
    body = ZOOM[start:ZOOM.index("\n}\n", start)]
    assert "h3_first_person_aim_fraction(local_player_index)" in body
    # (the unzoomed view keeps the share it used)
    assert "h3_fp_view_aim_fraction[local_player_index] = fraction" in FRAME
    assert "float h3_first_person_aim_fraction(short local_player_index)" in FRAME
