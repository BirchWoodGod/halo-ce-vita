"""Text chat at the carnage report.

- The lines are drawn over the report, which covers the HUD's: below its
  rule and left of its prompt (port/linux/game/chat.c, chat_draw_report,
  called from source/render/render.c after the report: it is drawn in the
  window past the players', over their views).
- The chat's keys work at the report, whose keys are otherwise the menus'
  (port/common/input/host/xinput_sdl.c).

Read from the source. (The host taking an OpenCE client's line there is
network_distributed_postgame_message's.)

Based on work by Guven and chester (OpenCE #904), relicensed GPL-3.0 under
the 12-05 grant."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CHAT = (ROOT / "port" / "linux" / "game" / "chat.c").read_text(encoding="utf-8")
INTERFACE = (ROOT / "source" / "interface" / "interface.c").read_text(encoding="utf-8")
RENDER = (ROOT / "source" / "render" / "render.c").read_text(encoding="utf-8")
INPUT = (ROOT / "port" / "common" / "input" / "host" / "xinput_sdl.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def test_drawn_over_the_report_not_under_it():
    assert "if (!carnage_report_up())" in function(CHAT, "chat_draw")
    assert "if (carnage_report_up())" in function(CHAT, "chat_draw_report")
    frame = function(RENDER, "render_nonplayer_frame")
    assert frame.index("game_engine_nonplayer_post_rasterize();") < frame.index("chat_draw_report();") < \
        frame.index("render_interface_end(TRUE);")
    assert "chat_draw_report" not in INTERFACE, "the players' views are covered by the report"
    lines = function(CHAT, "draw_lines")
    assert "game_engine_postgame_prompt(" in lines, "left of the report's prompt"
    assert "area.y0 = CHAT_REPORT_TOP;" in lines, "in the report's own 640 by 480"


def test_the_chat_keys_at_the_report():
    assert "keyboard_actions_held = keyboard_chat_actions(&input);" in INPUT
    keys = function(INPUT, "keyboard_chat_actions")
    for action in ("HALO_KEYBOARD_CHAT_ALL", "HALO_KEYBOARD_CHAT_TEAM", "HALO_KEYBOARD_CHAT_LOG"):
        assert action in keys
    menus = INPUT[INPUT.index("keyboard_gamepad(&input, &state->Gamepad);"):]
    assert menus.index("if (game_engine_showing_postgame())") < menus.index("keyboard_chat_actions(&input)")
