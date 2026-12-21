"""Text chat at the carnage report.

- The host takes a chat line from a client that loaded the round while the
  carnage report is up (OpenCE's clients say theirs there with the round's
  chat message), and nothing else of the round's
  (source/networking/network_server_message_handler.c,
  network_distributed_is_chat_line).
- The lines are drawn over the report, which covers the HUD's: below its
  rule and left of its prompt (port/linux/game/chat.c, chat_draw_report,
  called from source/render/render.c after the report: it is drawn in the
  window past the players', over their views).
- The chat's keys work at the report, whose keys are otherwise the menus'
  (port/linux/src/xinput_sdl.c).

network_distributed_is_chat_line is compiled alone; the rest is read from
the source.

Based on work by Guven and chester (OpenCE #904), relicensed GPL-3.0 under
the 12-05 grant."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HANDLER = (ROOT / "source" / "networking" / "network_server_message_handler.c").read_text(encoding="utf-8")
DISTRIBUTED = (ROOT / "port" / "linux" / "game" / "network_distributed.c").read_text(encoding="utf-8")
CHAT = (ROOT / "port" / "linux" / "game" / "chat.c").read_text(encoding="utf-8")
INTERFACE = (ROOT / "source" / "interface" / "interface.c").read_text(encoding="utf-8")
RENDER = (ROOT / "source" / "render" / "render.c").read_text(encoding="utf-8")
INPUT = (ROOT / "port" / "linux" / "src" / "xinput_sdl.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
typedef unsigned char byte;
typedef unsigned short word;
typedef int boolean;
struct distributed_message_header { word size; byte type; byte count; };
enum { @KINDS@ };
@FUNCTION@
int main(void)
{
	byte up[8] = { 8, 0, _distributed_message_chat_up, 1 };
	byte down[8] = { 8, 0, _distributed_message_chat_down, 1 };
	byte inputs[8] = { 8, 0, _distributed_message_player_inputs, 1 };

	printf("%d %d %d %d\n", network_distributed_is_chat_line(up, sizeof(up)),
		network_distributed_is_chat_line(up, 3), network_distributed_is_chat_line(down, sizeof(down)),
		network_distributed_is_chat_line(inputs, sizeof(inputs)));
	return 0;
}
"""


def test_only_a_chat_line_gets_through(tmp_path):
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    header = (ROOT / "port" / "linux" / "game" / "network_distributed.h").read_text(encoding="utf-8")
    match = re.search(r"enum distributed_message_type\s*\{(.*?)\};", header, re.S) or \
        re.search(r"enum\s*\{([^{}]*_distributed_message_chat_up[^{}]*)\}", header, re.S)
    if not match:
        pytest.skip("the message kinds' enum is not where this test looks")
    kinds = re.sub(r"/\*.*?\*/", "", match.group(1), flags=re.S)
    source = HARNESS.replace("@KINDS@", kinds).replace("@FUNCTION@",
        function(DISTRIBUTED, "network_distributed_is_chat_line"))
    (tmp_path / "test.c").write_text(source, encoding="utf-8")
    subprocess.run([compiler, "-std=c99", "-Wall", "-o", str(tmp_path / "test"), str(tmp_path / "test.c")],
        check=True)
    shown = subprocess.run([str(tmp_path / "test")], check=True, capture_output=True, text=True).stdout.split()
    assert shown == ["1", "0", "0", "0"]


def test_the_host_takes_it_at_the_report_from_a_loaded_machine():
    start = HANDLER.index("/* (in game, from a machine that has loaded it")
    test = HANDLER[start:HANDLER.index("network_distributed_handle_stream_message(", start)]
    assert "_network_game_server_state_ingame" in test
    assert "_network_game_server_state_postgame &&" in test
    assert "network_distributed_is_chat_line(message, message_buffer_size)" in test
    assert "network_game_server_client_machine_is_loaded(server, machine)" in test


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
