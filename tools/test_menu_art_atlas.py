"""The overlay's art atlas (port/linux/src/ui_overlay.c): a picture keeps
only its part that is not wholly clear (art_kept_part), so that a screen's
pictures all fit at the resolution ui_overlay_art_load gave them. Kept
whole, the Chupathingy main menu's at 1080 lines filled the atlas before
its last rows were in it, and PROFILES, SETTINGS and QUIT were halved to
fit and drawn blurrier than CAMPAIGN and MULTIPLAYER (#3136)."""
import re
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
OVERLAY = (ROOT / "port" / "linux" / "src" / "ui_overlay.c").read_text(encoding="utf-8")
MENUS = ROOT / "port" / "assets" / "menus"


def constant(name):
    match = re.search(r"\b" + name + r" = ([0-9 *]+),", OVERLAY)
    assert match, name
    return eval(match.group(1))


ART_SIZE = constant("ART_SIZE")
ART_PICTURE_ROWS = constant("ART_PICTURE_ROWS")
ART_GAP = constant("ART_GAP")
ART_COLUMN = constant("ART_COLUMN")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def fitted(width, height, want_width, want_height):
    """art_fit_to_window's size for a picture too large for the atlas, or
    None where halving it is as good"""
    if width // 2 >= want_width and height // 2 >= want_height:
        return None
    if want_width > width or want_height > height:
        shrink = min(width / want_width, height / want_height)
        want_width, want_height = want_width * shrink, want_height * shrink
    most = (ART_SIZE // 2) ** 2
    if want_width * want_height > most:
        shrink = (most / (want_width * want_height)) ** 0.5
        want_width, want_height = want_width * shrink, want_height * shrink
    to_width = min(int(want_width), ART_SIZE - 2 * ART_GAP - ART_COLUMN)
    to_height = min(int(want_height), ART_SIZE - ART_PICTURE_ROWS - 2 * ART_GAP)
    if to_width <= (width + 1) // 2 or to_height <= (height + 1) // 2:
        return None
    return to_width, to_height


def loaded(png, draw_width, draw_height, scale):
    """the picture as ui_overlay_art_load keeps it: halved while larger than
    half the atlas, or while half of it is as many pixels as the window has;
    made the window's size instead where halving would leave fewer"""
    image = Image.open(MENUS / png).convert("RGBA")
    while (image.width > ART_SIZE // 2 or image.height > ART_SIZE // 2 or
           (image.width // 2 >= int(draw_width * scale) and image.height // 2 >= int(draw_height * scale))):
        size = fitted(image.width, image.height, draw_width * scale, draw_height * scale)
        if size:
            return image.resize(size, Image.BILINEAR)
        image = image.resize(((image.width + 1) // 2, (image.height + 1) // 2), Image.BOX)
    return image


def kept_size(image, whole):
    if whole:
        return image.width, image.height
    box = image.getchannel("A").getbbox()
    if not box:
        return 1, 1
    left, top = max(0, box[0] - ART_GAP), max(0, box[1] - ART_GAP)
    right, bottom = min(image.width, box[2] + ART_GAP), min(image.height, box[3] + ART_GAP)
    return right - left, bottom - top


def fits(sizes):
    """art_add's skyline packing: whether every piece finds a place"""
    skyline = [0] * (ART_SIZE // ART_COLUMN)
    for width, height in sizes:
        columns = (width + 2 * ART_GAP + ART_COLUMN - 1) // ART_COLUMN
        best, best_top = -1, 0
        for column in range(0, ART_SIZE // ART_COLUMN - columns + 1):
            top = max(skyline[column:column + columns])
            if best < 0 or top < best_top:
                best, best_top = column, top
        if best < 0 or best_top + height + 2 * ART_GAP > ART_SIZE - ART_PICTURE_ROWS:
            return False
        for column in range(best, best + columns):
            skyline[column] = best_top + height + 2 * ART_GAP
    return True


def main_menu(scale, whole):
    """the main menu's pieces, in the order they go in: the logo, then each
    row as it is and lit (menu_main.c, menu_pictures.c)"""
    pieces = [loaded("svg/shell/main_menu/halo_logo.png", 640, 256, scale)]
    for row in ("menu_load_campaign", "menu_multiplayer", "menu_profile", "menu_settings", "menu_quit"):
        for index in (0, 1):
            pieces.append(loaded("ce/shell/main_menu/%s__%d.png" % (row, index), 256, 64, scale))
    return [kept_size(piece, whole) for piece in pieces]


def test_whole_pictures_did_not_fit_at_1080_lines():
    # (the cause: the last rows had to be halved)
    assert not fits(main_menu(1080 / 480, whole=True))


def test_the_kept_parts_fit_at_every_size():
    for lines in (540, 720, 1080, 1440, 2160):
        assert fits(main_menu(lines / 480, whole=False)), lines


def test_the_atlas_keeps_the_part_and_draws_only_it():
    add = function(OVERLAY, "art_add")
    assert "art_kept_part(pixels, width, height, &left, &top, &right, &bottom);" in add
    # (the whole picture's size stays the piece's: ui_overlay_art_size)
    assert "overlay.art[index].width = width;" in add
    assert "overlay.art[index].kept_width = kept_width;" in add
    part = function(OVERLAY, "art_kept_part")
    # (clear texels around the part, as the filtering read them)
    assert "ART_GAP" in part
    draw = function(OVERLAY, "ui_overlay_art_part")
    assert draw.count("art_kept_span(") == 2


def test_the_logo_is_kept_at_the_size_the_window_draws_it():
    # (halved to 960 wide, it was drawn stretched to 1440 at 1080 lines)
    assert loaded("svg/shell/main_menu/halo_logo.png", 640, 256, 1080 / 480).size == (1440, 576)
    # (larger windows: as much as a quarter of the atlas holds, more than half)
    width, height = loaded("svg/shell/main_menu/halo_logo.png", 640, 256, 1440 / 480).size
    assert width > 1440 and width * height <= (ART_SIZE // 2) ** 2
    # (smaller ones: halved, as before)
    assert loaded("svg/shell/main_menu/halo_logo.png", 640, 256, 720 / 480).size == (960, 384)
    load = function(OVERLAY, "ui_overlay_art_load")
    assert "art_fit_to_window(&pixels, &width, &height, draw_width, draw_height)" in load
