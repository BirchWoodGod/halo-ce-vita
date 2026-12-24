"""A network co-op client crashed drawing the marker over a teammate on a
Custom Edition campaign map whose globals have no multiplayer HUD bitmap:
the marker passed the missing bitmap to the texture cache, which read it
(source/interface/hud.c: hud_draw_friendly_indicator). No marker is drawn
there now. The player names' use of the same bitmap already checked."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HUD = (ROOT / "source" / "interface" / "hud.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def test_every_use_of_the_multiplayer_hud_bitmap_checks_it():
    marker = function(HUD, "hud_draw_friendly_indicator")
    assert "if (bitmap && _texture_cache_bitmap_get_hardware_format(bitmap, FALSE, TRUE))" in marker
    name = function(HUD, "hud_draw_player_name")
    lookup = name.index("interface_get_tag_index(_interface_bitmap_multiplayer_hud), 0, 0);")
    assert "if (bitmap)" in name[lookup:lookup + 200]
