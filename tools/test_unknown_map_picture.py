"""A map with no picture of its own shows the question mark, not another
map's picture (#4399). Without Halo PC's ui.map the map lists' unknown level
picture is the Xbox's own: frame 13 of ui.map's mp_map_grafix, the frame its
System Link screen shows for a map it doesn't know (frame 9 is Blood
Gulch's)."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MAP_LIST = (ROOT / "port" / "common" / "ui" / "game" / "ui_map_list.c").read_text(encoding="utf-8")
SYSTEM_LINK = (ROOT / "source" / "interface" / "ui_widget_game_data_input_functions.c").read_text(encoding="utf-8")


def test_system_link_unknown_frame_is_13():
    assert re.search(r'strstr\(map_name, "longest"\)\)\s*map_bitmap->animation\.current_frame_index = 12;\s*'
                     r'else\s*map_bitmap->animation\.current_frame_index = 13;', SYSTEM_LINK)


def test_unknown_picture_is_the_question_mark():
    assert "XBOX_UNKNOWN_LEVEL_PICTURE = XBOX_MAP_COUNT," in MAP_LIST
    assert "XBOX_MAP_COUNT = 13," in MAP_LIST
    body = MAP_LIST[MAP_LIST.index("short ui_map_list_unknown_picture(\n"):]
    body = body[:body.index("\n}\n")]
    assert "return XBOX_UNKNOWN_LEVEL_PICTURE;" in body
    assert "return 9;" not in body


def test_no_row_starts_with_blood_gulch():
    # (a pack's or Custom Edition map's row without a picture of its own)
    assert "short picture_index = 9;" not in MAP_LIST
    assert "xbox_index : 9;" not in MAP_LIST
