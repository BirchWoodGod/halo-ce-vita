"""A mod's high-res picture of a HUD bitmap (port/common/content/game/mod_hud_pictures.c,
port/linux/src/hud_hires.c; docs/mods.md, HUD pictures): name.hires.png
beside the bitmap's tag, drawn in place of its first bitmap with the
high-res HUD on, when it is a whole multiple of the bitmap's size."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PICTURES = (ROOT / "port" / "common" / "content" / "game" / "mod_hud_pictures.c").read_text(encoding="utf-8")
HIRES = (ROOT / "port" / "linux" / "src" / "hud_hires.c").read_text(encoding="utf-8")
MODS = (ROOT / "port" / "common" / "content" / "game" / "mods.c").read_text(encoding="utf-8")
DOCS = (ROOT / "docs" / "mods.md").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def fits(png_width, png_height, width, height):
    """mod_picture_slot's rule, as hud_hires_asset_fits has it"""
    return (png_width % width == 0 and png_height % height == 0 and
            png_width // width == png_height // height and png_width // width >= 2)


def test_only_the_huds_tags_are_looked_for():
    update = function(PICTURES, "mod_hud_pictures_update")
    assert '#define HUD_TAG_PREFIX "ui\\\\hud\\\\"' in PICTURES
    assert "strncmp(name, HUD_TAG_PREFIX, sizeof(HUD_TAG_PREFIX) - 1)" in update
    assert '#define HIRES_FILE_EXTENSION ".hires.png"' in PICTURES
    assert "mods_tag_file_find(tag_index, HIRES_FILE_EXTENSION)" in update
    # (a 2D first bitmap only)
    assert "bitmap_group_try_and_get_bitmap(tag_index, 0)" in update
    assert "bitmap->type != 0" in update


def test_a_picture_is_found_by_its_bitmaps_place_in_the_texture_cache():
    at = function(PICTURES, "mod_hud_picture_at")
    for check in ("bitmap->cache_block_index != NONE", "(unsigned long)bitmap->base_address == address",
                  "bitmap->width == width", "bitmap->height == height"):
        assert check in at


def test_the_mods_follow_reloads_and_let_go_with_the_map():
    update = function(MODS, "mods_update")
    assert "mod_hud_pictures_update(remove_all)" in update
    let_go = function(MODS, "mods_let_go")
    assert "mod_hud_pictures_update(TRUE)" in let_go
    # (a change makes the texture cache ask again)
    assert "hud_hires_mod_pictures_changed();" in PICTURES
    assert "settings_changes++;" in function(HIRES, "hud_hires_mod_pictures_changed")


def test_a_picture_is_drawn_only_with_the_high_res_hud_and_before_the_stock_one():
    find = function(HIRES, "hud_hires_override_find")
    mod = find.index("mod_hud_picture_at(")
    assert find.rindex("if (hud_enabled)", 0, mod) > 0
    assert mod < find.index("hud_hires_asset_at(")
    # (the stock texture's checksum is not asked of a mod's picture)
    assert mod < find.index("crc32(")


def test_the_fit_rule():
    slot = function(HIRES, "mod_picture_slot")
    assert "mod_pictures[slot].width % width || mod_pictures[slot].height % height" in slot
    assert "mod_pictures[slot].width / width != mod_pictures[slot].height / height" in slot
    assert "mod_pictures[slot].width / width < 2" in slot
    assert fits(512, 512, 64, 64)
    assert fits(256, 128, 64, 32)
    assert not fits(64, 64, 64, 64)       # the same size: nothing gained
    assert not fits(200, 200, 64, 64)     # not a whole multiple
    assert not fits(256, 512, 64, 64)     # not the same both ways


def test_only_8_bit_rgba_is_read_and_a_bad_file_is_logged():
    slot = function(HIRES, "mod_picture_slot")
    assert "png[24] != 8 || png[25] != 6 || png[28] != 0" in slot
    assert "is not an 8-bit RGBA PNG: its bitmap is drawn as it is" in slot
    assert "not a multiple of its %lux%lu bitmap: the bitmap is drawn as it is" in slot


def test_every_texture_path_takes_a_mod_picture():
    assert "if (mod_picture_asset(asset))" in function(HIRES, "hud_hires_override_texture")
    assert "if (mod_picture_asset(asset))" in function(HIRES, "hud_hires_override_pixels")


def test_the_docs_say_how():
    assert "## HUD pictures" in DOCS
    assert "tags/ui/hud/bitmaps/combined/hud_waypoints.hires.png" in DOCS
    assert "8-bit RGBA PNG" in DOCS
