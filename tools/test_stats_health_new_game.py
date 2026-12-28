"""A dedicated server's health sample starts over with each game
(port/linux/game/game_events.c, begin_game).

update_health measures frames only while a game is recorded. Without the
reset, a new game's first frame was measured from the last frame of the game
before, so after hours empty the slowest frame went past an int as
hundredths of a millisecond, and Delta Stats refused the whole game
(game issue #4390).

    python3 -m pytest tools/test_stats_health_new_game.py
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = (ROOT / "port" / "linux" / "game" / "game_events.c").read_text(encoding="utf-8")


def function_body(name):
	start = SOURCE.index("static void %s(" % name)
	open_brace = SOURCE.index("\n{", start)
	end = SOURCE.index("\n}\n", open_brace)
	return SOURCE[open_brace:end]


def test_begin_game_resets_the_health_sample_before_recording():
	body = function_body("begin_game")
	recording = body.index("game_events.recording = TRUE;")
	for field, value in (("health_time", "0"), ("frame_time", "0"), ("frames", "0"),
			("frame_sum", "0.0"), ("frame_most", "0.0")):
		match = re.search(r"game_events\.%s = %s;" % (field, re.escape(value)), body)
		assert match, "begin_game does not reset game_events.%s" % field
		assert match.start() < recording, "game_events.%s is reset after recording starts" % field


def test_update_health_measures_from_the_last_frame():
	# (the reset matters because the first frame is measured from frame_time
	# whenever it is set)
	body = function_body("update_health")
	assert "if (game_events.frame_time)" in body
	assert "now - game_events.frame_time" in body
