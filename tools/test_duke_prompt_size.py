"""The menus' prompt buttons drawn as the Duke's (input.button_style "duke",
port/linux/src/ui_overlay.c): the size of the Xbox's own button pictures,
which they stand for, and the words right after them as on the Xbox; the
other styles and the keyboard's key caps keep the bars' sizes (#1872)."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OVERLAY = (ROOT / "port" / "linux" / "src" / "ui_overlay.c").read_text(encoding="utf-8")
HEADER = (ROOT / "port" / "linux" / "src" / "ui_overlay.h").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def test_every_prompt_size_comes_from_one_place():
    assert "#define UI_PROMPT_BUTTON_SIZE ui_overlay_prompt_button_size(0)" in HEADER
    assert "#define UI_PROMPT_BUTTON_SIZE_SMALL ui_overlay_prompt_button_size(1)" in HEADER
    assert "float ui_overlay_prompt_button_size(int small);" in HEADER


def test_the_bars_sizes_stay_for_the_other_styles_and_the_keyboard():
    size = function(OVERLAY, "ui_overlay_prompt_button_size")
    assert "return small ? 14.0f : 18.0f;" in size
    # (the Duke's only, and never the keyboard's key caps)
    assert "style == BUTTON_STYLE_DUKE && style_scheme(style) != PROMPT_SCHEME_KEYBOARD" in size
    # (the builds without DKrumpp's Duke art draw no Duke buttons)
    assert size.index("#ifdef HALO_HD_BUTTONS") < size.index("BUTTON_STYLE_DUKE")


def test_the_duke_sizes_are_the_xboxs_pictures():
    size = function(OVERLAY, "ui_overlay_prompt_button_size")
    match = re.search(r"return small \? ([0-9.]+)f : ([0-9.]+)f;", size)
    assert match
    small, full = float(match.group(1)), float(match.group(2))
    # (on a 1080-line screen the Xbox's buttons fill 51 pixels, its _sm
    # ones 39; the Duke's art fills 0.889 of its size: 36 pixels at 18)
    fill = 36.0 / (18.0 * 1080.0 / 480.0)
    assert abs(full * fill * 1080.0 / 480.0 - 51.0) < 1.5
    assert abs(small * fill * 1080.0 / 480.0 - 39.0) < 1.5
    assert small < full


def test_the_words_follow_the_dukes_buttons_closely_in_the_menus_only():
    advance = function(OVERLAY, "icon_advance")
    assert "style == BUTTON_STYLE_DUKE && flat_override < 0" in advance
    # (drawn and measured alike, so that a bar's layout and its drawing agree)
    assert "return icon_advance(icon, size, style, flat_override);" in function(OVERLAY, "button_width_look")
    assert "return icon_advance(icon, size, style, flat_override);" in function(OVERLAY, "button_look")
    # (the HUD's buttons pass a look of their own and keep their width)
    assert "button_look(button, size, x, y, color, 1, color >> 8)" in function(OVERLAY, "ui_overlay_hud_button")
