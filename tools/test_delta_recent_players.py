"""Recent Players: join and looks (port/linux/src/delta_services/delta_social.c,
port/linux/src/delta_profile.c, Halo 2's RECENT PLAYERS in
port/linux/game/halo2/h2_menu.c):

- a recent player's "looks" (appearance sync's shape, {"2": {"appearance"}})
  is read, Halo 2's kept and every other title's passed over; a look that
  isn't 8 numbers up to 255 is none;
- the look's model (Spartan or Elite) and first color are what the row
  begins with, as Halo 2's recent players cache kept them;
- Join Game on a recent player asks the site's join by their handle, as a
  friend's is (the site says whether their game takes this player); a
  handle not on the list is refused here;
- A on a recent row opens their options (Join Game, Send Friend Request),
  and B goes back to RECENT PLAYERS.

Needs a C compiler; no game assets.
"""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "port" / "linux" / "src"
SERVICES = SRC / "delta_services"
INCLUDE = ROOT / "port" / "linux" / "include"
GAME = ROOT / "port" / "linux" / "game"

PROGRAM = r"""
#include "delta_services.h"
#include "delta_social.h"
#include "titles.h"
#include "social.h"
#include "delta_profile.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

static const char *const STATE =
	"{\"you\": {\"handle\": \"church\", \"display\": \"Church\"},"
	" \"friends\": [], \"requests\": {\"incoming\": [], \"outgoing\": []}, \"invites\": [],"
	" \"recent\": ["
	"{\"handle\": \"tucker\", \"display\": \"Tucker\", \"time\": 5, \"map\": \"lockout\", \"friend\": false,"
	" \"requested\": false, \"looks\": {\"1\": {\"color\": \"3\"}, \"2\": {\"appearance\": \"4 1 2 3 10 5 0 1\"},"
	" \"3\": {\"model\": \"elite\", \"armor\": \"a b c d\"}}},"
	"{\"handle\": \"caboose\", \"display\": \"\", \"time\": 4, \"map\": \"\", \"friend\": true, \"requested\": false,"
	" \"looks\": {\"2\": {\"appearance\": \"4 1 2 3 10 5 0 999\"}}},"
	"{\"handle\": \"grif\", \"display\": \"\", \"time\": 3, \"map\": \"midship\", \"friend\": false, \"requested\": true}"
	"], \"cursor\": \"a\"}";

static struct social_state parsed;
static int joins;
static char joined[32];

static int title(void) { return TITLE_HALO2; }
static int linked(char *handle, int size) { snprintf(handle, (size_t)size, "%s", "church"); return 1; }
static int state(struct social_state *out, int *serial) { *out = parsed; *serial = 1; return DELTA_SERVICE_OK; }
static int join(const char *handle) { joins++; snprintf(joined, sizeof(joined), "%s", handle); return 7; }
static int join_answer(int serial, char *link, int size, char *line, int line_size)
{
	snprintf(link, (size_t)size, "%s", "halo://join/0123456789abcdef0123");
	return DELTA_SERVICE_OK;
}

static struct delta_services_backend backend;

int main(void)
{
	struct delta_social_recent rows[8];
	char line[128], link[192];
	int count, model = -1, color = -1;

	backend.title = title;
	backend.profile_linked = linked;
	backend.social_state = state;
	backend.social_join = join;
	backend.social_join_answer = join_answer;
	delta_services_use(&backend);

	CHECK(delta_profile_parse_social(STATE, &parsed) == 1 && parsed.recent_count == 3, "the state read");
	CHECK(!strcmp(parsed.recent[0].halo2_look, "4 1 2 3 10 5 0 1"), "Halo 2's look kept");
	CHECK(!strcmp(parsed.recent[0].map, "lockout") && !parsed.recent[0].is_friend, "the rest of the row as before");
	CHECK(!parsed.recent[2].halo2_look[0], "no looks said: none");

	count = delta_social_recent(rows, 8);
	CHECK(count == 3, "the rows");
	CHECK(!strcmp(rows[0].halo2_look, "4 1 2 3 10 5 0 1"), "the row's look");
	CHECK(!rows[1].halo2_look[0], "a look that isn't one: none");
	CHECK(delta_social_halo2_look(rows[0].halo2_look, &model, &color) && model == 1 && color == 4, "an Elite, color 4");
	CHECK(delta_social_halo2_look("0 0 0 0 0 0 0 0", &model, &color) && model == 0 && color == 0, "a Spartan");
	CHECK(!delta_social_halo2_look("1 2 3", NULL, NULL) && !delta_social_halo2_look("", NULL, NULL) &&
		!delta_social_halo2_look(NULL, NULL, NULL) && !delta_social_halo2_look("1 2 3 4 5 6 7 8 9", NULL, NULL),
		"not looks");

	CHECK(delta_social_join_recent("tucker", line, sizeof(line)) == DELTA_SERVICE_WAITING && joins == 1 &&
		!strcmp(joined, "tucker"), "a recent player's game asked by handle");
	CHECK(delta_social_join_answer(link, sizeof(link), line, sizeof(line)) == DELTA_SERVICE_OK &&
		!strcmp(link, "halo://join/0123456789abcdef0123"), "its answer, as a friend's");
	CHECK(delta_social_join_recent("sarge", line, sizeof(line)) == DELTA_SERVICE_REFUSED && joins == 1 &&
		!strcmp(line, "They aren't on your recent players."), "not on the list: refused here");

	printf("%s\n", failures ? "FAILED" : "PASS");
	return failures != 0;
}
"""

SOURCES = [SERVICES / "delta_services.c", SERVICES / "delta_social.c", SERVICES / "delta_presence.c", SERVICES / "delta_titles.c",
           SERVICES / "delta_identity.c", SRC / "social.c", SRC / "discord_activity.c", SRC / "delta_profile.c"]


def compiler():
    found = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not found:
        pytest.skip("no C compiler")
    return found


def test_recent_players(tmp_path):
    shutil.copy(INCLUDE / "titles.h", tmp_path / "titles.h")
    source = tmp_path / "recent_players_check.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "recent_players_check"
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror",
                    "-DHALO_GAME_BROWSER", f"-I{tmp_path}", f"-I{SERVICES}", f"-I{SRC}", "-o", str(binary), str(source)]
                   + [str(path) for path in SOURCES], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip().endswith("PASS")


def test_halo2_recent_players_options():
    menu = (GAME / "halo2" / "h2_menu.c").read_text(encoding="utf-8")
    choose = menu[menu.index("static boolean h2_menu_social_choose(char const *id)\n{"):]
    choose = choose[:choose.index("\n}\n")]
    recent = choose[choose.index("if (h2_menu_dialog == _h2_menu_dialog_recent)"):]
    recent = recent[:recent.index("if (h2_menu_dialog == _h2_menu_dialog_recent_player)")]
    assert "h2_menu_social_switch(_h2_menu_dialog_recent_player);" in recent
    assert "DELTA_SOCIAL_ACT_ADD" not in recent
    options = choose[choose.index("if (h2_menu_dialog == _h2_menu_dialog_recent_player)"):]
    assert "h2_menu_recent_join(h2_menu_social.handle);" in options and "DELTA_SOCIAL_ACT_ADD" in options
    back = menu[menu.index("static boolean h2_menu_social_back(short screen, unsigned long now)\n{"):]
    back = back[:back.index("\n}\n")]
    assert "_h2_menu_dialog_recent_player ? _h2_menu_dialog_recent" in back
    join = menu[menu.index("static void h2_menu_recent_join(char const *handle)\n{"):]
    join = join[:join.index("\n}\n")]
    assert "delta_social_join_recent(" in join and "h2_menu_friend_join.on = TRUE;" in join
