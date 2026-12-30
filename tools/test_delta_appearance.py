"""Appearance sync (port/linux/src/delta_services/delta_appearance.c and
port/linux/game/appearance_sync.c):

- each title's fields are the ones titles.txt keeps, and only plain values
  go into a look or a save;
- a save's JSON is the site's shape, with the serial it was made on;
- the site's answers (the read, a save, a refused save) are read, and a
  look with a field that isn't the title's, or a value that isn't plain, is
  left out;
- the choice: a newer look on the site wins, even over an edit made here
  on an older one; an edit on the site's serial goes up; a look with no
  copy on the site goes up;
- Halo 1's color goes the same way, from the profile's own primary color,
  in Halo 1's main menu only, and never onto the Legacy wire;
- Halo 1's requests are not touched: browser.c sends the look only to
  /v1/game/appearance, and nothing else in the services names it.

Needs a C compiler; no game assets.
"""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "port" / "linux" / "src"
SERVICES = SRC / "delta_services"

PROGRAM = r"""
#include "delta_appearance.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

int main(void)
{
	struct delta_appearance_look look, looks[4];
	char fields[1024];
	const char *answer;
	int count;

	CHECK(!strcmp(delta_appearance_field(2, 0), "appearance") && !delta_appearance_field(2, 1), "Halo 2's one field");
	CHECK(!strcmp(delta_appearance_field(3, 3), "emblem") && !delta_appearance_field(3, 4), "Halo 3's four");
	CHECK(!strcmp(delta_appearance_field(1, 0), "color"), "Halo 1's color");
	CHECK(!delta_appearance_field(0, 0) && !delta_appearance_field(4, 0) && !delta_appearance_field(-1, 0), "no other title");

	CHECK(delta_appearance_value_plain("mjolnir cqb eva scout"), "plain");
	CHECK(!delta_appearance_value_plain("") && !delta_appearance_value_plain("a\"b") &&
		!delta_appearance_value_plain("<b>") && !delta_appearance_value_plain("caf\xc3\xa9"), "not plain");

	memset(&look, 0, sizeof(look));
	look.title = 3;
	CHECK(delta_appearance_add(&look, "model", "elite"), "a field added");
	CHECK(delta_appearance_add(&look, "colors", "1E3A8A C0C0C0 FFAA00"), "another");
	CHECK(delta_appearance_add(&look, "model", "spartan") && look.count == 2, "the same field replaced");
	CHECK(!delta_appearance_add(&look, "name", "Church") && !delta_appearance_add(&look, "armor", "a\\b"),
		"not the title's, not plain");
	CHECK(!strcmp(delta_appearance_value(&look, "model"), "spartan") && !delta_appearance_value(&look, "armor"), "values");

	CHECK(delta_appearance_save_fields(fields, sizeof(fields), &look, 4) > 0 &&
		!strcmp(fields, "\"title\": 3, \"base_serial\": 4, \"look\": {\"model\": \"spartan\", \"colors\": \"1E3A8A C0C0C0 FFAA00\"}"),
		"a save's members");
	CHECK(delta_appearance_save_fields(fields, 20, &look, 4) == -1 && !fields[0], "no room");
	look.count = 0;
	CHECK(delta_appearance_save_fields(fields, sizeof(fields), &look, 0) == -1, "an empty look");

	answer = "{\"looks\": [{\"title\": 2, \"serial\": 5, \"look\": {\"appearance\": \"1 2 3 4 5 6 0 1\"}, \"updated\": 9},"
		" {\"title\": 3, \"serial\": 2, \"look\": {\"model\": \"elite\", \"emblem\": \"12 3 0 7 1 0\"}, \"updated\": 9},"
		" {\"title\": 7, \"serial\": 1, \"look\": {\"x\": \"y\"}}]}";
	count = delta_appearance_answer(answer, (int)strlen(answer), looks, 4);
	CHECK(count == 2, "the read: two looks, a title not kept here passed over");
	CHECK(looks[0].title == 2 && looks[0].serial == 5 && !strcmp(delta_appearance_value(&looks[0], "appearance"), "1 2 3 4 5 6 0 1"),
		"Halo 2's");
	CHECK(looks[1].title == 3 && looks[1].serial == 2 && looks[1].count == 2 &&
		!strcmp(delta_appearance_value(&looks[1], "emblem"), "12 3 0 7 1 0"), "Halo 3's");
	answer = "{\"looks\": []}";
	CHECK(delta_appearance_answer(answer, (int)strlen(answer), looks, 4) == 0, "none kept");
	answer = "{\"title\": 3, \"serial\": 6, \"look\": {\"model\": \"elite\"}, \"updated\": 9}";
	CHECK(delta_appearance_answer(answer, (int)strlen(answer), looks, 1) == 1 && looks[0].serial == 6, "a save's answer");
	answer = "{\"error\": \"A newer look is kept.\", \"title\": 3, \"serial\": 7, \"look\": {\"model\": \"spartan\"}}";
	CHECK(delta_appearance_answer(answer, (int)strlen(answer), looks, 1) == 1 && looks[0].serial == 7 &&
		!strcmp(delta_appearance_value(&looks[0], "model"), "spartan"), "a refused save's: the newer look");
	answer = "{\"title\": 3, \"serial\": 7, \"look\": {\"model\": \"spartan\", \"name\": \"Church\"}}";
	CHECK(delta_appearance_answer(answer, (int)strlen(answer), looks, 1) == 0, "a field not the title's: left out");
	answer = "{\"title\": 3, \"serial\": 7, \"look\": {\"model\": \"<script>\"}}";
	CHECK(delta_appearance_answer(answer, (int)strlen(answer), looks, 1) == 0, "not plain: left out");
	answer = "{\"error\": \"too many requests\"}";
	CHECK(delta_appearance_answer(answer, (int)strlen(answer), looks, 1) == 0, "an error alone");
	CHECK(delta_appearance_answer("nope", 4, looks, 1) == -1 && delta_appearance_answer("{\"looks\": [", 11, looks, 1) == -1,
		"not JSON");

	looks[0].serial = 5;
	looks[0].count = 1;
	CHECK(delta_appearance_decide(0, 0, 1, NULL) == DELTA_APPEARANCE_SEND, "none on the site: up");
	CHECK(delta_appearance_decide(0, 0, 0, NULL) == DELTA_APPEARANCE_KEEP, "none anywhere");
	CHECK(delta_appearance_decide(0, 0, 1, &looks[0]) == DELTA_APPEARANCE_TAKE, "a new device takes the site's");
	CHECK(delta_appearance_decide(3, 1, 1, &looks[0]) == DELTA_APPEARANCE_TAKE, "a stale edit loses");
	CHECK(delta_appearance_decide(5, 1, 1, &looks[0]) == DELTA_APPEARANCE_SEND, "an edit on the site's serial: up");
	CHECK(delta_appearance_decide(5, 0, 1, &looks[0]) == DELTA_APPEARANCE_KEEP, "the same");
	CHECK(delta_appearance_decide(9, 0, 1, &looks[0]) == DELTA_APPEARANCE_SEND, "the site behind: up again");

	printf(failures ? "FAILED\n" : "PASS\n");
	return failures != 0;
}
"""


def compiler():
    found = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not found:
        pytest.skip("no C compiler")
    return found


def test_appearance(tmp_path):
    source = tmp_path / "appearance_check.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "appearance_check"
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror",
                    f"-I{SERVICES}", f"-I{SRC}", "-o", str(binary), str(source), str(SERVICES / "delta_appearance.c")],
                   check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip().endswith("PASS")


def test_the_fields_match_the_site_and_the_stores():
    # (the same fields titles.txt keeps: h2_port_stubs.c and h3_appearance.c)
    stubs = (ROOT / "port" / "linux" / "game" / "halo2" / "h2_port_stubs.c").read_text(encoding="utf-8")
    halo3 = (ROOT / "port" / "linux" / "game" / "halo2" / "h3_appearance.c").read_text(encoding="utf-8")
    assert 'TITLE_PROFILE_HALO2, "appearance"' in stubs
    for field in ("model", "armor", "colors", "emblem"):
        assert f'TITLE_PROFILE_HALO3, "{field}"' in halo3
    # (an edit goes up: both stores tell the sync)
    assert "appearance_sync_edited(player_profile_index, TITLE_PROFILE_HALO2)" in stubs
    assert "appearance_sync_edited(profile_index, TITLE_PROFILE_HALO3)" in halo3


def test_halo1_requests_untouched():
    browser = (SRC / "browser.c").read_text(encoding="utf-8")
    assert browser.count('"/v1/game/appearance"') == 1
    social = (SRC / "social.c").read_text(encoding="utf-8")
    assert "appearance" not in social
    for path in SERVICES.glob("*.c"):
        if path.name != "delta_appearance.c":
            assert "delta_appearance" not in path.read_text(encoding="utf-8"), path.name


def test_a_look_that_arrives_shows_in_the_open_menus():
    # (a look written from the site counted; Halo 3's menu, which holds a
    # copy in its appearance panes, reads it again when the count changes.
    # Halo 2's menus read the profile each time they draw)
    halo2 = ROOT / "port" / "linux" / "game" / "halo2"
    sync = (ROOT / "port" / "linux" / "game" / "appearance_sync.c").read_text(encoding="utf-8")
    assert "appearance_sync.taken++" in sync
    menu = (halo2 / "h3_menu.c").read_text(encoding="utf-8")
    update = menu[menu.index("void h3_menu_update(void)\n{"):]
    update = update[:update.index("\n}\n")]
    assert "appearance_sync_taken() != seen" in update and "look_from_store();" in update
    h2 = (halo2 / "h2_menu.c").read_text(encoding="utf-8")
    shown = h2[h2.index("static void h2_menu_appearance_shown("):]
    assert "h2_emblem_profile_get(player_models_first_profile(), emblem);" in shown[:shown.index("\n}\n")]


def test_halo1_color_follows_the_profile_off_the_wire():
    game = ROOT / "port" / "linux" / "game"
    sync = (game / "appearance_sync.c").read_text(encoding="utf-8")
    # (Halo 1's color is always synced; Halo 2's and Halo 3's only with the mode)
    titles = sync[sync.index("appearance_sync_titles[] ="):]
    titles = titles[:titles.index("};")]
    assert titles.index("TITLE_PROFILE_HALO1") < titles.index("#ifdef HALO_HALO2") < titles.index("TITLE_PROFILE_HALO2")
    # (read from and written to the profile's own primary color; random isn't a look)
    assert "player.primary_color_index < 0" in sync
    assert "player.primary_color_index = (short)color;" in sync and "player_profile_save(profile, &player);" in sync
    # (only Halo 1's main menu runs it from the main loop)
    assert "title_current() == TITLE_HALO1 && main_menu_is_active()" in sync
    main = (ROOT / "source" / "main" / "main.c").read_text(encoding="utf-8")
    assert "appearance_sync_halo1_update();" in main
    # (nothing here reaches a game's wire: the network game, the Legacy
    # messages or Delta Peer)
    for name in ("network_game", "delta_peer", "legacy_", "network_client", "network_server"):
        assert name not in sync, name
