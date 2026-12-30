"""Halo PC's countdown of a time limit's end in the HUD's messages
(source/game/game_engine.c, game_engine_update_time_remaining).

The seconds that get a line (game_engine_time_remaining_shown_at, built
alone): 20:00, 15:00, 10:00, each minute from 5:00 to 1:00, :30, then :05
to :01, and no others. The countdown runs on Custom Edition, Halo PC
and MCC maps alone: Xbox content (its maps, Stubbs, CE+ Xbox) stays as the Xbox
had it.

Needs a C compiler; no game assets.
"""

import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent

PROGRAM = r"""
#include <stdio.h>

typedef int boolean;

FUNCTION

int main(void)
{
	long second;

	for (second = 0; second <= 3600; second++)
		if (game_engine_time_remaining_shown_at(second))
			printf("%ld\n", second);
	return 0;
}
"""


def engine():
    return (ROOT / "source/game/game_engine.c").read_text(encoding="latin-1")


def function(name):
    match = re.search(r"static (?:boolean|void) " + name + r"\(.*?\n\}\n", engine(), re.S)
    assert match, name
    return match.group(0)


def test_the_lines_shown(tmp_path):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    seconds = re.search(r"GAME_ENGINE_TIME_REMAINING_SECONDS = (\d+)", engine())
    assert seconds and seconds.group(1) == "5"
    source, binary = tmp_path / "shown.c", tmp_path / "shown"
    source.write_text(PROGRAM.replace("FUNCTION", "enum { GAME_ENGINE_TIME_REMAINING_SECONDS = 5 };\n" +
                                      function("game_engine_time_remaining_shown_at")))
    subprocess.run([cc, "-std=c11", "-Wall", "-Werror", str(source), "-o", str(binary)], check=True)
    shown = [int(line) for line in subprocess.run([str(binary)], capture_output=True, text=True,
                                                     check=True).stdout.split()]
    assert shown == [1, 2, 3, 4, 5, 30, 60, 120, 180, 240, 300, 600, 900, 1200]


def test_custom_edition_halo_pc_and_mcc_alone():
    update = function("game_engine_update_time_remaining")
    stop = update[:update.index("game_engine_time_remaining_second = NONE;")]
    assert "(!CACHE_FILE_TAGS_ARE_CE() && !mcc_cache_tags_loaded())" in stop, \
        "no countdown off Custom Edition, Halo PC and MCC maps (the Xbox's keep none)"
    assert "hud_print_message(player->local_player_index, message)" in update


def test_called_each_tick_of_the_game():
    body = engine()[engine().index("void game_engine_update(\n"):]
    body = body[:body.index("\n}\n")]
    assert "game_engine_update_time_remaining();" in body
