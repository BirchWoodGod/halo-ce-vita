"""A Halo 2 prompt's button in Halo 2's font (source/interface/ui_widget.c,
render_state_bitmap): the words after it keep their space, as Halo 2's hint
text does ("Hold [X] to swap for"). Halo CE's icons' offsets, made for its
font's 3 pixels given back after each run of text, pulled the button back
over the space before it and started "to" on it ("Hold [X]to swap").

    python3 -m pytest tools/test_h2_prompt_icon_gap.py
"""
import re
from pathlib import Path

SOURCE = (Path(__file__).resolve().parent.parent / "source" / "interface" / "ui_widget.c").read_text(encoding="utf-8")


def bitmap_function():
	start = SOURCE.index("static void render_state_bitmap(\n\trectangle2d *bounds,\n\trectangle2d *cursor_bounds,\n\tpixel32 color,\n\tstruct icon_hud_element_definition *icon)\n{")
	return SOURCE[start:SOURCE.index("\n}\n", start)]


def test_button_not_pulled_over_its_space():
	body = bitmap_function()
	assert re.search(r"point\.x = \(short\)\(HALO2_ELSE\(.*h2_font_is_halo2\(draw_string_get_font\(\)\) && icon->offset\.x < 0 \? 0 : icon->offset\.x", body)


def test_words_start_after_the_drawn_button():
	body = bitmap_function()
	assert "drawn_x1 = (short)(point.x + (clip ? clip->x1 - clip->x0 : 1.0f) * bitmap->width * scale + 1.0f)" in body
	assert re.search(r"h2_font_is_halo2\(draw_string_get_font\(\)\) && !TEST_FLAG\(icon->flags, _hud_icon_absolute_width_bit\) && cursor_bounds->x0 < drawn_x1\) cursor_bounds->x0 = drawn_x1;", body)


def test_halo_ce_font_unchanged():
	# (only Halo 2's font: Halo CE's own icons keep their offsets)
	body = bitmap_function()
	assert body.count("h2_font_is_halo2(draw_string_get_font()) &&") == 2
