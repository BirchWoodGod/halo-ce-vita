"""A Halo 2 prompt's button sits on the line where Halo 2's button glyph does
(port/linux/game/halo2/h2_font.c, h2_font_button_middle; used by
source/interface/ui_widget.c render_state_bitmap): conduit-13's U+E45A, the
button MCC's prompts name, has its top on the ascent and its foot a
sixteenth of the ascent below the baseline, so its middle is 17/32 of the
ascent below the ascent's line. Halo CE's icon offsets sat it low, its foot
well under the words.

The glyph is read from MCC's h2_fonts where they are here
(HALO_H2_FONTS: the folder of MCC's h2_fonts), skipped where not.

    python3 -m pytest tools/test_h2_prompt_button_middle.py
"""
import os
import struct
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
FONT_C = (ROOT / "port" / "linux" / "game" / "halo2" / "h2_font.c").read_text(encoding="utf-8")
WIDGET = (ROOT / "source" / "interface" / "ui_widget.c").read_text(encoding="utf-8")
FONTS = [Path(os.environ["HALO_H2_FONTS"])] if os.environ.get("HALO_H2_FONTS") else []


def test_middle_from_the_ascent():
	assert "*middle = (real)cursor->y0 + (real)font->ascending_height * 17.0f / 32.0f;" in FONT_C
	assert "if (!h2_font_is_halo2(font_index) || !cursor || !middle)" in FONT_C


def test_button_drawn_on_it():
	assert ("if (h2_font_button_middle(draw_string_get_font(), cursor_bounds, &middle)) point.y = (short)(middle + 0.5f * "
		"(clip ? clip->y1 - clip->y0 : 1.0f) * bitmap->height * scale + 0.5f);") in WIDGET


def test_halo2_button_glyph_box():
	path = next((p / "conduit-13" for p in FONTS if (p / "conduit-13").is_file()), None)
	if not path:
		pytest.skip("no MCC h2_fonts here")
	data = path.read_bytes()
	ascent = struct.unpack_from("<h", data, 0x204)[0]
	index = struct.unpack_from("<I", data, 0x400 + 4 * 0xE45A)[0]
	_, _, width, height, _, origin_y = struct.unpack_from("<6h", data, 0x40400 + 16 * index)
	assert origin_y == ascent
	# (its box's middle, from the ascent's line, as a share of the ascent)
	assert height / 2 / ascent == pytest.approx(17 / 32)
