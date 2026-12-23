"""A dead network co-op player watches their own body for four seconds, longer
than the host's respawn wait, then a teammate; a new game or a checkpoint's
restore forgets the last body; the director keeps the camera on the body in
co-op and goes back to it after a respawn and a death between frames.

showing_own_body and coop_spectate_reset are taken from
port/linux/game/coop_spectate.c and compiled with stand-ins; the director's
and network_coop.c's parts are read from the source.

Based on work by Guven and chester (OpenCE #908), relicensed GPL-3.0 under
the 12-05 grant."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SPECTATE = (ROOT / "port" / "linux" / "game" / "coop_spectate.c").read_text(encoding="utf-8")
COOP = (ROOT / "port" / "linux" / "game" / "network_coop.c").read_text(encoding="utf-8")
DIRECTOR = (ROOT / "source" / "camera" / "director.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


def block(source, start, end):
    first = source.index(start)
    return source[first:source.index(end, first) + len(end)]


HARNESS = r"""
#include <stdio.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define TICKS_PER_SECOND 30
#define MAXIMUM_LOCAL_PLAYERS 4
@DEFINE@
@STRUCT@
@GLOBALS@
@FUNCTIONS@
int main(void)
{
	struct coop_spectate_death *death = &coop_spectate_deaths[0];
	long tick;
	long last = NONE;

	/* the body from tick 100: shown while under four seconds */
	for (tick = 100; tick < 100 + 10 * TICKS_PER_SECOND; tick++)
	{
		if (showing_own_body(death, 7, tick))
			last = tick;
	}
	printf("shown %ld\n", last - 100 + 1);
	/* past the host's respawn wait (92 ticks, then a test twice a second) */
	printf("respawn %d\n", showing_own_body(death, 8, 1000) && showing_own_body(death, 8, 1000 + 92 + 15));
	/* the same body again later: no view of it, until a reset */
	printf("same %d\n", showing_own_body(death, 8, 2000));
	coop_spectate_watched[0] = 3;
	coop_spectate_reset();
	printf("reset %d %ld\n", showing_own_body(death, 8, 2000), coop_spectate_watched[0]);
	/* no body: nothing to show */
	printf("none %d\n", showing_own_body(death, NONE, 3000));
	return 0;
}
"""


@pytest.fixture(scope="module")
def output(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    define = re.search(r"^#define SPECTATE_DEATH_TICKS .*$", SPECTATE, re.M).group(0)
    source = HARNESS.replace("@DEFINE@", define)
    source = source.replace("@STRUCT@", block(SPECTATE, "struct coop_spectate_death\n{", "};"))
    source = source.replace("@GLOBALS@",
        block(SPECTATE, "static long coop_spectate_watched[", ";") + "\n" +
        block(SPECTATE, "static struct coop_spectate_death coop_spectate_deaths[", "};"))
    source = source.replace("@FUNCTIONS@",
        function(SPECTATE, "showing_own_body") + function(SPECTATE, "coop_spectate_reset"))
    folder = tmp_path_factory.mktemp("coop_death_camera")
    (folder / "test.c").write_text(source, encoding="utf-8")
    subprocess.run([compiler, "-std=c99", "-Wall", "-Werror", "-o", str(folder / "test"), str(folder / "test.c")],
        check=True)
    lines = subprocess.run([str(folder / "test")], check=True, capture_output=True, text=True).stdout.splitlines()
    return dict(line.split(" ", 1) for line in lines)


def test_four_seconds_of_the_body(output):
    assert output["shown"] == "120"


def test_the_body_outlasts_the_hosts_respawn_wait(output):
    assert output["respawn"] == "1"


def test_a_reset_shows_the_same_body_again(output):
    assert output["same"] == "0"
    assert output["reset"] == "1 -1"


def test_no_body_spectates_at_once(output):
    assert output["none"] == "0"


def test_reset_on_a_new_game_and_both_reverts():
    assert "coop_spectate_reset();" in function(COOP, "network_coop_new_game")
    assert "coop_spectate_reset();" in function(COOP, "network_coop_reverted")
    assert "coop_spectate_reset();" in function(COOP, "network_coop_checkpoint_reset")


def test_the_director_keeps_the_body_and_compares_the_target():
    choose = function(DIRECTOR, "director_choose_camera_game")
    assert "->switch_timer = FLT_MAX;" in choose[choose.index("dead_camera_new("):]
    assert "player->dead_unit_index" in choose
    assert "(coop && ((struct dead_camera *)director->camera_data)->unit_index != target_unit_index)" in choose
