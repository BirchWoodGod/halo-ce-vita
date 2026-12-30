"""Tests which gamepads get the game's four ports (port/common/input/host/xinput_sdl.c:
gamepads_choose, gamepads_used_update and gamepad_ports_assign, taken from
the source and compiled alone): up to four listed play as they always did;
with more than four listed (virtual pads, receivers), a gamepad that holds
a port in split screen keeps it wherever it is in the list, and one that had
a button pressed gets a port before a device nobody holds.
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = (ROOT / "port" / "common" / "input" / "host" / "xinput_sdl.c").read_text(encoding="utf-8")


def function(name):
    match = re.search(r"^static [^;\n]*\b" + name + r"\([^;{]*?\)\s*\n\{", SOURCE, re.M | re.S)
    assert match, name
    return SOURCE[match.start():SOURCE.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
#include <string.h>
typedef int BOOL;
typedef unsigned int SDL_JoystickID;
#define TRUE 1
#define FALSE 0
#define PORT_COUNT 4
enum { MAXIMUM_LISTED_GAMEPADS = 32 };
static SDL_JoystickID used_gamepad_ids[MAXIMUM_LISTED_GAMEPADS];
static SDL_JoystickID port_gamepad_ids[PORT_COUNT];
static BOOL port_gamepad_kept[PORT_COUNT];
static SDL_JoystickID first_gamepad_id;
static BOOL first_keyboard;
@FUNCTIONS@

/* one poll, as sdl_gamepads does it: the ids listed, the ones with a button
down (a bit each), whether people play here; prints each port's gamepad */
static void poll(char const *what, const SDL_JoystickID *listed, int count, unsigned pressed_bits, BOOL keep)
{
	BOOL pressed[MAXIMUM_LISTED_GAMEPADS];
	SDL_JoystickID chosen_ids[PORT_COUNT];
	int chosen[PORT_COUNT], port_of[PORT_COUNT];
	int index, found, ports, port;

	for (index = 0; index < count; index++)
		pressed[index] = (pressed_bits >> index) & 1;
	if (count > PORT_COUNT)
		gamepads_used_update(listed, pressed, count);
	found = gamepads_choose(listed, count, keep, chosen);
	for (index = 0; index < found; index++)
		chosen_ids[index] = listed[chosen[index]];
	ports = gamepad_ports_assign(chosen_ids, found, keep, port_of);
	printf("%s %d:", what, ports);
	for (port = 0; port < PORT_COUNT; port++)
		printf(" %u", port_gamepad_ids[port]);
	printf("\n");
}

int main(void)
{
	SDL_JoystickID four[] = { 11, 12, 13, 14 };
	SDL_JoystickID five[] = { 1, 2, 3, 4, 50 };
	SDL_JoystickID six[] = { 1, 2, 3, 4, 50, 60 };
	SDL_JoystickID moved[] = { 1, 2, 3, 4, 70, 12, 11 };
	SDL_JoystickID fewer[] = { 1, 2, 3, 50 };

	/* four or fewer: connection order, as ever */
	poll("four", four, 4, 0, FALSE);
	poll("two", four, 2, 0, FALSE);
	/* five, nobody pressing: the first four listed */
	poll("five", five, 5, 0, FALSE);
	/* the fifth has a button pressed: it has a port from then on */
	poll("fifth-pressed", five, 5, 1u << 4, FALSE);
	poll("fifth-released", five, 5, 0, FALSE);
	/* a sixth pressed too: both, before the ones nobody holds */
	poll("sixth-pressed", six, 6, 1u << 5, FALSE);
	/* split screen starts: they keep what they hold */
	poll("split", six, 6, 0, TRUE);
	/* unplugged, its port is kept: for a gamepad someone presses a button
	on, not for a device nobody holds */
	poll("unplugged", five, 5, 0, TRUE);
	poll("replugged", six, 6, 0, TRUE);
	poll("replugged-pressed", six, 6, 1u << 5, TRUE);

	/* split screen with two real pads, then virtual ones listed before
	them: both keep their ports, fifth and later in the list as they are */
	memset(port_gamepad_ids, 0, sizeof(port_gamepad_ids));
	memset(port_gamepad_kept, 0, sizeof(port_gamepad_kept));
	memset(used_gamepad_ids, 0, sizeof(used_gamepad_ids));
	poll("pair", four, 2, 0, TRUE);
	poll("pair-listed-late", moved, 7, 0, TRUE);
	/* back to four or fewer listed: the list's order again */
	poll("fewer", fewer, 4, 0, FALSE);
	return 0;
}
"""


@pytest.fixture(scope="module")
def output(tmp_path_factory):
    compiler = shutil.which("cc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    names = ["gamepad_used", "gamepads_used_update", "gamepads_choose", "gamepad_ports_assign"]
    folder = tmp_path_factory.mktemp("gamepad_ports")
    (folder / "test.c").write_text(HARNESS.replace("@FUNCTIONS@", "\n".join(function(name) for name in names)),
        encoding="utf-8")
    subprocess.run([compiler, "-std=gnu99", "-Wall", "-Werror", "-o", str(folder / "test"), str(folder / "test.c")],
        check=True)
    lines = subprocess.run([str(folder / "test")], check=True, capture_output=True, text=True).stdout.splitlines()
    return dict(line.split(" ", 1) for line in lines)


def test_four_or_fewer_take_the_ports_in_the_lists_order(output):
    assert output["four"] == "4: 11 12 13 14"
    assert output["two"] == "2: 11 12 0 0"
    assert output["fewer"] == "4: 1 2 3 50"


def test_with_more_than_four_the_first_four_until_one_is_used(output):
    assert output["five"] == "4: 1 2 3 4"


def test_a_gamepad_listed_fifth_gets_a_port_once_a_button_is_pressed(output):
    assert output["fifth-pressed"] == "4: 1 2 3 50"
    # (and keeps it after the button is let go)
    assert output["fifth-released"] == "4: 1 2 3 50"
    assert output["sixth-pressed"] == "4: 1 2 50 60"


def test_split_screen_keeps_each_gamepads_port(output):
    assert output["split"] == "4: 1 2 50 60"
    # (60 unplugged: its port is kept, not given to a device nobody holds)
    assert output["unplugged"] == "4: 1 2 50 0"
    assert output["replugged"] == "4: 1 2 50 0"
    assert output["replugged-pressed"] == "4: 1 2 50 60"


def test_a_gamepad_that_holds_a_port_keeps_it_listed_fifth_or_later(output):
    assert output["pair"] == "2: 11 12 0 0"
    assert output["pair-listed-late"] == "2: 11 12 0 0"


def test_every_listed_gamepad_is_looked_at():
    # (the list is walked whole, not to the fourth)
    body = function("sdl_gamepads")
    assert "found < PORT_COUNT" not in body
    assert "gamepads_choose(" in body
