"""Halo 2 overlays take no static data (#3862's other finding): Halo 2's
sampler (the decompilation's animation_sample_clip_nodes) samples an
animation's static data for a base animation only; an overlay - a face's
phonemes, an emotion, an aiming or seat overlay - is its animated data over
the pose under it. Our decode added the overlay's static data as a change
too (port/linux/game/halo2/h2_animation.c, static_data_used); both of its
decodes (decode and the cutscenes' windowed h2_animation_source_decode)
now leave it out.

    python3 -m pytest tools/test_h2_overlay_static.py
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ANIMATION = (ROOT / "port" / "linux" / "game" / "halo2" / "h2_animation.c").read_text(encoding="utf-8")


def function(signature):
    match = re.search(r"^" + re.escape(signature) + r"\([^;{]*?\)\s*\n\{", ANIMATION, re.M | re.S)
    assert match, signature
    return ANIMATION[match.start():ANIMATION.index("\n}\n", match.end()) + 3]


def test_an_overlay_takes_no_static_data():
    used = function("H2_ALIGN static boolean static_data_used")
    assert "type != ANIMATION_OVERLAY" in used
    assert re.search(r"ANIMATION_OVERLAY = 1,", ANIMATION)


def test_both_decodes_ask():
    assert "static_data_used(out->type)" in function("H2_ALIGN static boolean decode")
    assert "static_data_used(s->type)" in function("H2_ALIGN boolean h2_animation_source_decode")
