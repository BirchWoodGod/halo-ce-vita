"""Halo 2's co-op sign-in (port/linux/game/halo2/h2_menu.c): the players a
Cooperative campaign starts with are the controllers that joined on the
sign-in screen, each on their own controller, in the controllers' order.
Two play at the least, as the Xbox's co-op, and a controller that joined and
was then unplugged plays no one. h2_menu_signin_continue and
h2_menu_signin_connected, taken from the source, compiled and run.

    python3 -m pytest tools/test_h2_coop_signin.py
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = (ROOT / "port" / "linux" / "game" / "halo2" / "h2_menu.c").read_text(encoding="utf-8")


def function(name):
	match = re.search(r"^static [^;\n]*\b" + name + r"\([^;{]*?\)\s*\n\{", SOURCE, re.M | re.S)
	assert match, name
	return SOURCE[match.start():SOURCE.index("\n}\n", match.end()) + 3]


PROGRAM = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define MAXIMUM_NUMBER_OF_LOCAL_PLAYERS 4
#define H2_MENU_SCREEN_LEVELS 3
static struct { boolean joined[4]; boolean held[4]; } h2_menu_signin;
static boolean plugged[4];
static short controllers[4] = { NONE, NONE, NONE, NONE };
static short player_spawn_count = 1;
static short opened = NONE;
static boolean input_has_gamepad(short controller) { return plugged[controller]; }
static void player_ui_reset_single_player_local_player_controllers(void) { memset(controllers, 0xFF, sizeof(controllers)); }
static void player_ui_set_single_player_local_player_controller(short player, short controller) { controllers[player] = controller; }
static void platform_log(char const *format, ...) { (void)format; }
static void h2_menu_open(short screen) { opened = screen; }
%s
%s
int main(int argc, char **argv)
{
	int k;

	for (k = 0; k < 4; k++)
	{
		h2_menu_signin.joined[k] = argv[1][k] == '1';
		plugged[k] = argv[2][k] == '1';
	}
	(void)argc;
	h2_menu_signin_continue();
	printf("%%d %%d %%d %%d %%d %%d\n", player_spawn_count, controllers[0], controllers[1], controllers[2], controllers[3], opened);
	return 0;
}
"""


@pytest.fixture(scope="module")
def signin(tmp_path_factory):
	cc = shutil.which("cc")
	if not cc:
		pytest.skip("no C compiler")
	folder = tmp_path_factory.mktemp("coop_signin")
	(folder / "signin.c").write_text(
		PROGRAM % (function("h2_menu_signin_connected"), function("h2_menu_signin_continue")), encoding="utf-8")
	subprocess.run([cc, "-o", str(folder / "signin"), str(folder / "signin.c")], check=True)

	def run(joined, plugged):
		out = subprocess.run([str(folder / "signin"), joined, plugged], check=True, capture_output=True, text=True)
		values = [int(value) for value in out.stdout.split()]
		return values[0], values[1:5], values[5]
	return run


def test_four_controllers_play_four(signin):
	assert signin("1111", "1111") == (4, [0, 1, 2, 3], 3)


def test_a_controller_that_stayed_out_is_skipped(signin):
	# controllers 1, 2 and 4 joined: the third player plays on the fourth controller
	assert signin("1101", "1111") == (3, [0, 1, 3, -1], 3)


def test_two_play_at_the_least(signin):
	# the first player alone: the second player's view waits for the second controller
	assert signin("1000", "1000") == (2, [0, 1, -1, -1], 3)


def test_the_first_player_needs_no_gamepad(signin):
	# the keyboard's player and one controller on the second port
	assert signin("1100", "0100") == (2, [0, 1, -1, -1], 3)


def test_a_joined_controller_unplugged_plays_no_one(signin):
	assert signin("1110", "1101") == (2, [0, 1, -1, -1], 3)
