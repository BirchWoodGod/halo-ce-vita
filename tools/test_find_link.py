"""FIND GAME's link, halo://find/<playlist> (the site's Play page).

Checked here, from port/linux/src/social.c on its own:

- social_find_link_key reads the playlist's ID as /v1/match lists it: 1 to
  32 of a-z, 0-9 and _, capitals read as small letters, one slash at its end
  allowed; anything else in it (a dot, a dash, a query, a second part, too
  long, nothing) is a find link that doesn't read; any other text is no find
  link at all;
- social_link_handed_over passes every halo://find/ link (and party links,
  as before) from a second copy to the one running, which reads it.

And that the game's link paths take it (source checks): the second copy's
hand-over (p2p.c's command_line_link), a link opened while the game runs or
handed over (join_invite_text, p2p_invite_received), the command line of a
copy started for it (browser_find_take_link), and the menus, which open
FIND GAME with the playlist chosen and never search on their own.

Needs a C compiler; no game assets.
"""

import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "port/linux/src"

PROGRAM = r"""
#include "social.h"
#include "discord_activity.h"

#include <stdio.h>
#include <string.h>

/* (social.c's status lines and map names, unused here) */
int discord_activity_status_line(const struct discord_activity_game *game, char *text, int size)
{
	(void)game;
	if (size > 0)
		text[0] = 0;
	return 0;
}

void discord_activity_map_name(const char *map, int campaign, char *text, int size)
{
	(void)campaign;
	if (size > 0)
		snprintf(text, (size_t)size, "%s", map ? map : "");
}

static int failures;

static void key_is(const char *text, int expected, const char *key)
{
	char found[SOCIAL_MATCH_ID_SIZE];
	int read;

	memset(found, 'x', sizeof(found));
	read = social_find_link_key(text, found, sizeof(found));
	if (read != expected || strcmp(found, key))
	{
		printf("FAIL: \"%s\": %d \"%s\", expected %d \"%s\"\n", text ? text : "(null)", read, found, expected, key);
		failures++;
	}
}

static void handed_over(const char *text, int expected)
{
	if (social_link_handed_over(text) != expected)
	{
		printf("FAIL: handed over \"%s\": expected %d\n", text ? text : "(null)", expected);
		failures++;
	}
}

int main(void)
{
	char small[8];

	key_is("halo://find/team_slayer", 1, "team_slayer");
	key_is("halo://find/rumble/", 1, "rumble");
	key_is("HALO://FIND/Big_Team", 1, "big_team");
	key_is("halo://find/a", 1, "a");
	key_is("halo://find/abcdefghijklmnopqrstuvwxyz012345", 1, "abcdefghijklmnopqrstuvwxyz012345");
	key_is("halo://find/abcdefghijklmnopqrstuvwxyz0123456", -1, "");
	key_is("halo://find/", -1, "");
	key_is("halo://find//", -1, "");
	key_is("halo://find/team-slayer", -1, "");
	key_is("halo://find/team.slayer", -1, "");
	key_is("halo://find/team slayer", -1, "");
	key_is("halo://find/team%20slayer", -1, "");
	key_is("halo://find/rumble?go=1", -1, "");
	key_is("halo://find/rumble#x", -1, "");
	key_is("halo://find/rumble/x", -1, "");
	key_is("halo://find/rumble//", -1, "");
	key_is("halo://find/../join/1234", -1, "");
	key_is("halo://find/\xc3\xa9", -1, "");
	key_is("halo://find/rumble\n", -1, "");
	key_is("halo://join/1234", 0, "");
	key_is("halo://party/ABCDEF", 0, "");
	key_is("halo://findx/rumble", 0, "");
	key_is("https://stats.chupathingy.org/find/rumble", 0, "");
	key_is(" halo://find/rumble", 0, "");
	key_is("", 0, "");
	key_is(NULL, 0, "");
	/* (a key too small for an ID: none read) */
	if (social_find_link_key("halo://find/rumble", small, sizeof(small)) != -1 || small[0])
	{
		printf("FAIL: a small key\n");
		failures++;
	}

	handed_over("halo://find/team_slayer", 1);
	handed_over("halo://find/no.such", 1);
	handed_over("halo://find/abcdefghijklmnopqrstuvwxyz0123456789abcdefghijklmnopqrstuvwxyz", 1);
	handed_over("halo://party/ABCDEF", 1);
	handed_over("halo://party/ABCDEFabcdefghijklmnopqrstuvwxyz0123456789abcdefghijklmnopqrstuvwxyz", 0);
	handed_over("halo://key/00", 0);
	handed_over("halo://join/1234", 0);
	handed_over("--fullscreen", 0);
	handed_over(NULL, 0);

	printf("%d failures\n", failures);
	return failures != 0;
}
"""


def test_find_link_reading(tmp_path):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    source = tmp_path / "find_link.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "find_link"
    subprocess.run([cc, "-std=c11", "-Wall", "-Werror", "-I", str(SOURCE), "-iquote", str(SOURCE.parent / "include"), str(source),
                    str(SOURCE / "social.c"),
                    "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


def function_body(text, signature):
    start = text.index(signature)
    open_brace = text.index("{", start)
    depth = 0
    for index in range(open_brace, len(text)):
        if text[index] == "{":
            depth += 1
        elif text[index] == "}":
            depth -= 1
            if not depth:
                return text[open_brace:index + 1]
    raise AssertionError(signature)


def test_find_link_paths():
    p2p = (SOURCE / "p2p.c").read_text()
    # (a second copy started for the link hands it to the one running)
    assert "social_link_handed_over(text)" in function_body(p2p, "static int command_line_link(")
    # (opened while running: macOS's open event, a handed-over link, Android's file, Discord)
    assert "browser_find_link(text)" in function_body(p2p, "static int join_invite_text(")
    assert "browser_find_link(text)" in function_body(p2p, "void p2p_invite_received(")

    browser = (SOURCE / "browser.c").read_text()
    # (a copy started for the link reads its own command line)
    assert "posix_command_line_argument" in function_body(browser, "int browser_find_take_link(")

    game = ROOT / "port/common/ui/game"
    screens = (game / "menu_screens.c").read_text()
    assert "menu_find_game_link_update(menu_open)" in function_body(screens, "void menu_screens_update(")
    # (the link opens FIND GAME with the playlist chosen; only A searches)
    update = function_body((game / "menu_find_game.c").read_text(), "void menu_find_game_link_update(")
    assert "guide_match_playlist_find" in update
    assert not re.search(r"guide_match_search|match_act|browser_match_act", update)
