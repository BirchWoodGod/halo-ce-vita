"""Delta Stats with bots in the game (game issue #4423): a game a person
played in is recorded and sent, each bot's line marked "bot"; a game of bots
alone is not sent. Both kinds of bots count: the multiplayer bots
(mpbots.c) and a dedicated server's bots module ([C] Red vs Blue's,
HALO_SERVER_BOTS). The site counts bots' lines for no player, leaderboard or
record (docs/delta/stats.md, "Bots").

The log (port/linux/src/event_log.c) is built with tools/tests/
event_log_bots_test.c and run; the recorder (port/linux/game/game_events.c)
is checked by its source.

    python3 -m pytest tools/test_stats_bot_games.py
"""
import json
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "port" / "linux" / "src"
EVENTS = (ROOT / "port" / "linux" / "game" / "game_events.c").read_text(encoding="utf-8")


def compiler():
	for name in ("cc", "clang", "gcc"):
		if shutil.which(name):
			return name
	pytest.skip("needs a C compiler")


@pytest.fixture(scope="module")
def program(tmp_path_factory):
	built = tmp_path_factory.mktemp("event_log_bots") / "event_log_bots_test"
	subprocess.run([compiler(), "-std=c99", "-Wall", "-Werror", "-I", str(SOURCE),
		str(ROOT / "tools/tests/event_log_bots_test.c"), str(SOURCE / "event_log.c"), "-lm", "-o", str(built)], check=True)
	return built


def run(program, which):
	"""(the batches it printed, None for none; and whether the log still records after each)"""
	out = subprocess.run([str(program), which], capture_output=True, text=True, check=True).stdout
	parts = re.split(r"^recording (\d)$", out, flags=re.M)
	batches = []
	for text, recording in zip(parts[0::2], parts[1::2]):
		text = text.strip()
		batches.append((None if text == "(none)" else json.loads(text), recording == "1"))
	return batches


def function_body(name):
	start = re.search(r"^(?:static )?\w+ %s\(" % name, EVENTS, re.M).start()
	open_brace = EVENTS.index("\n{", start)
	return EVENTS[open_brace:EVENTS.index("\n}\n", open_brace)]


def test_a_game_with_people_and_bots_is_sent_with_the_bots_marked(program):
	(batch, recording), = run(program, "people")
	assert batch and not recording
	lines = {p["name"]: p for p in batch["players"]}
	assert [lines[n]["bot"] for n in ("Walter", "Guven", "Sarge", "Church")] == [False, False, True, True]
	# (a bot's line is in full, as a Chupathingy player's: an OpenCE player's is the minimum)
	assert "assists" in lines["Sarge"] and "weapons" in lines["Church"]
	assert "assists" not in lines["Guven"]
	# (the kills between bots and people keep their slots)
	assert [(k["killer"], k["victim"]) for k in batch["kills"]] == [(0, 3), (3, 0), (2, 1)]
	# (the batch is schema 2, as before: no field is new)
	assert batch["schema"] == 2


def test_a_game_of_bots_alone_is_not_sent(program):
	(part, recording_after_part), (final, recording_after_final) = run(program, "bots")
	assert part is None and recording_after_part, "a part of a bots-only game so far: nothing sent, the game goes on"
	assert final is None and not recording_after_final, "a bots-only game's end: nothing sent, the log done"


def test_a_line_marked_a_bot_after_it_began_is_a_bots(program):
	(batch, _), = run(program, "late")
	lines = {p["name"]: p for p in batch["players"]}
	assert lines["Tucker"]["bot"] is True and lines["Walter"]["bot"] is False
	# (in full, now a bot's, not an OpenCE player's minimum)
	assert "weapons" in lines["Tucker"]


def test_the_recorder_no_longer_drops_games_with_bots():
	update = function_body("game_events_update")
	assert "not recorded" not in update
	assert "mpbots_game_has_bots()" not in update
	assert "game_has_bots()" in update


def test_both_kinds_of_bots_are_marked():
	body = function_body("player_is_bot")
	assert "server_bots_machine_is_bot(" in body and "#ifdef HALO_SERVER_BOTS" in body
	assert "mpbots_player_is_bot(" in body and "#if HALO_MPBOTS" in body
	track = function_body("track_player")
	assert "identity.bot = player_is_bot(player_index)" in track
	# (and a bot learned of later: update_players marks its line)
	assert "event_log_player_bot(tracked->slot)" in function_body("update_players")
	has_bots = function_body("game_has_bots")
	assert "mpbots_game_has_bots()" in has_bots and "server_bots_game_has_bots()" in has_bots


def test_the_docs_say_so():
	docs = (ROOT / "docs/delta/stats.md").read_text(encoding="utf-8")
	assert "### Bots" in docs and '"bot": true' in docs and "bots alone" in docs
