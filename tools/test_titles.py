"""Titles (port/linux/include/titles.h, port/linux/game/titles.c).

- each mode's copy has its title: Project Ark's Halo 2 and Halo 3, Stubbs
  and Shadowrun are never Halo 1, and everything else is;
- a host of any title but Halo 1 advertises its network version with the
  closed bit, so no Halo build (ours or OpenCE's) lists or joins it; a Halo 1
  host's number is as it was;
- a copy lists only its own title's games: a Halo copy hides a Shadowrun
  game, even one from before titles that is not closed, and a Shadowrun
  copy shows its own title's closed games and hides Halo's;
- a GOAT H1 host's closed bit still hides its game;
- the keys read back to their titles.

Needs a C compiler; no game assets.
"""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
INCLUDE = ROOT / "port" / "linux" / "include"

HEADER_PROGRAM = r"""
#include "titles.h"
#include "game_list_rules.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

/* (a list's rule as the game's lists read a game: browser.c, p2p_lobby.c) */
static int shown(unsigned version, int delta, int engine, unsigned long capabilities, int own)
{
	return game_list_joinable(titles_version_for(version, titles_listed_title(engine, capabilities), own), delta, 29, 44);
}

int main(void)
{
	int title;

	CHECK(titles_advertised_version(44, TITLE_HALO1) == 44, "a Halo 1 host's number is as it was");
	CHECK(titles_advertised_version(44, TITLE_UNKNOWN) == 44, "an unknown title is Halo 1");
	for (title = TITLE_HALO2; title < NUMBER_OF_TITLES; title++)
		CHECK(titles_advertised_version(44, title) == (44 | 0x8000), "another title's host is closed");
	CHECK(TITLES_CLOSED_VERSION == GAME_LIST_CLOSED_VERSION, "the same closed bit as the lists'");

	CHECK(titles_listed_title(2, 0) == TITLE_HALO1, "Slayer is Halo 1");
	CHECK(titles_listed_title(6, 0x7ffbfc1ful) == TITLE_HALO1, "Bomb on a Delta host is Halo 1");
	CHECK(titles_listed_title(8, 0) == TITLE_SHADOWRUN, "engine 8 is Shadowrun");
	CHECK(titles_listed_title(1, 0x80000000ul) == TITLE_SHADOWRUN, "capability 31 is Shadowrun");

	/* (a Halo copy) */
	CHECK(shown(44, 1, 2, 0x7ffbfc1ful, TITLE_HALO1), "a Halo copy shows a Halo Delta game");
	CHECK(shown(41, 0, 2, 0, TITLE_HALO1), "a Halo copy shows an OpenCE game");
	CHECK(!shown(44, 1, 8, 0xfffbfc1ful, TITLE_HALO1), "a Halo copy hides an old Shadowrun host (not closed)");
	CHECK(!shown(44 | 0x8000, 1, 8, 0xfffbfc1ful, TITLE_HALO1), "a Halo copy hides a closed Shadowrun host");
	CHECK(!shown(44 | 0x8000, 0, 2, 0, TITLE_HALO1), "a GOAT H1 closed game stays hidden");

	/* (a Shadowrun copy) */
	CHECK(shown(44 | 0x8000, 1, 8, 0xfffbfc1ful, TITLE_SHADOWRUN), "a Shadowrun copy shows its closed host");
	CHECK(shown(44, 1, 8, 0xfffbfc1ful, TITLE_SHADOWRUN), "a Shadowrun copy shows an old Shadowrun host");
	CHECK(!shown(44, 1, 2, 0x7ffbfc1ful, TITLE_SHADOWRUN), "a Shadowrun copy hides Halo games");

	/* (a Project Ark copy: no game of either listed title) */
	CHECK(!shown(44, 1, 2, 0x7ffbfc1ful, TITLE_HALO2), "an Ark copy hides Halo games");
	CHECK(!shown(44 | 0x8000, 1, 8, 0xfffbfc1ful, TITLE_HALO2), "an Ark copy hides Shadowrun games");

	for (title = TITLE_HALO1; title < NUMBER_OF_TITLES; title++)
		CHECK(titles_from_key(titles_key(title)) == title, "each key reads back");
	CHECK(titles_from_key("halo") == TITLE_UNKNOWN && titles_from_key("") == TITLE_UNKNOWN &&
		titles_from_key(NULL) == TITLE_UNKNOWN, "no title for another key");
	CHECK(!strcmp(titles_key(99), "halo1") && !strcmp(titles_name(-1), "Halo"), "out of range is Halo 1");
	CHECK(!strcmp(titles_report_key(TITLE_HALO2), "halo2") && !strcmp(titles_report_key(TITLE_HALO3), "halo3"),
		"Project Ark's reports say their title");
	CHECK(!titles_report_key(TITLE_HALO1) && !titles_report_key(TITLE_UNKNOWN) && !titles_report_key(TITLE_STUBBS) &&
		!titles_report_key(TITLE_SHADOWRUN) && !titles_report_key(99), "any other's say none, as before");
	/* (ODST, hidden: never reported, never a listed game's) */
	CHECK(!titles_report_key(TITLE_HALO3ODST), "ODST's games say no title");
	CHECK(titles_listed_title(2, 0x7ffbfc1ful) != TITLE_HALO3ODST && titles_listed_title(8, 0) != TITLE_HALO3ODST,
		"no listed game is ODST's");
	CHECK(!shown(44 | 0x8000, 1, 2, 0x7ffbfc1ful, TITLE_HALO3ODST), "an ODST copy shows no Halo or Ark game");
	printf("%s\n", failures ? "FAILED" : "PASS");
	return failures != 0;
}
"""

# titles.c alone, with stand-ins for the modes it asks (its headers' names)
STAND_INS = {
    "cseries.h": "typedef int boolean;\n#define TRUE 1\n#define FALSE 0\n",
    "game/game_engine.h": "enum { game_engine_shadowrun = 8 };\n",
    "ark_mode.h": "enum { _ark_game_none = 0, _ark_game_halo2 = 2, _ark_game_halo3 = 3 };\nint ark_mode_game(void);\n",
    "halo2_mode.h": "int halo2_mode_game(void);\nboolean halo3odst_mode_active(void);\n"
                   "int halo2_mode_title_of_map(char const *map_name);\n",
    "stubbs_mode.h": "boolean stubbs_mode_active(void);\n",
    "shadowrun_mode.h": "boolean shadowrun_mode_active(void);\n",
    "delta.h": "enum { _delta_capability_shadowrun = 31 };\n",
}

MODES_PROGRAM = r"""
#include <stdio.h>
#include <string.h>

int title_current(void);
unsigned int title_advertised_version(unsigned int version);
int title_of_listed_game(int engine, unsigned long capabilities, unsigned int version, char const *map_name);

static const char *mode;

int ark_mode_game(void) { return !strcmp(mode, "ark") ? 2 : !strcmp(mode, "halo3") ? 3 : 0; }
int halo2_mode_game(void) { return !strcmp(mode, "h2") ? 2 : !strcmp(mode, "h2h3") || !strcmp(mode, "odst") ? 3 : 0; }
int halo3odst_mode_active(void) { return !strcmp(mode, "odst"); }
int halo2_mode_title_of_map(char const *map_name) { return !strcmp(map_name, "zanzibar") ? 2 : 0; }
int stubbs_mode_active(void) { return !strcmp(mode, "stubbs"); }
int shadowrun_mode_active(void) { return !strcmp(mode, "s"); }

int main(int count, char **arguments)
{
	mode = count > 1 ? arguments[1] : "";
	printf("%d %u %d %d %d\n", title_current(), title_advertised_version(44),
		title_of_listed_game(2, 0, 44 | 0x8000, "zanzibar"), title_of_listed_game(2, 0, 44, "zanzibar"),
		title_of_listed_game(2, 0, 44 | 0x8000, "bloodgulch"));
	return 0;
}
"""


def compiler():
    found = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not found:
        pytest.skip("no C compiler")
    return found


def test_titles_header(tmp_path):
    # (the headers alone: port/linux/include has stand-ins for the C
    # library's own headers)
    shutil.copy(INCLUDE / "titles.h", tmp_path / "titles.h")
    shutil.copy(ROOT / "port" / "linux" / "src" / "game_list_rules.h", tmp_path / "game_list_rules.h")
    source = tmp_path / "titles_check.c"
    source.write_text(HEADER_PROGRAM)
    binary = tmp_path / "titles_check"
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Werror", f"-I{tmp_path}", "-o", str(binary), str(source)],
                   check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


@pytest.fixture(scope="module")
def modes_binary(tmp_path_factory):
    folder = tmp_path_factory.mktemp("titles_modes")
    for name, text in STAND_INS.items():
        (folder / name).parent.mkdir(parents=True, exist_ok=True)
        (folder / name).write_text(text)
    shutil.copy(INCLUDE / "titles.h", folder / "titles.h")
    (folder / "main.c").write_text(MODES_PROGRAM)
    binary = folder / "run"
    subprocess.run([compiler(), "-std=gnu11", f"-I{folder}", "-o", str(binary),
                    str(ROOT / "port" / "linux" / "game" / "titles.c"), str(folder / "main.c")], check=True)
    return binary


@pytest.mark.parametrize("mode, title", [
    ("vanilla", 1), ("spv3", 1), ("cex", 1), ("", 1),
    ("ark", 2), ("halo3", 3), ("stubbs", 4), ("s", 5), ("h2", 2), ("h2h3", 3), ("odst", 6),
])
def test_each_mode_has_its_title(modes_binary, mode, title):
    got, advertised, *_ = subprocess.run([str(modes_binary), mode], capture_output=True, text=True,
                                         check=True).stdout.split()
    assert int(got) == title
    # (and only Halo 1 advertises its number open: Ark, Stubbs and
    # Shadowrun hosts are never taken for Halo games)
    assert int(advertised) == (44 if title == 1 else 44 | 0x8000)


def test_ark_mode_is_never_halo1(modes_binary):
    for mode in ("ark", "halo3", "h2", "h2h3", "odst"):
        got = subprocess.run([str(modes_binary), mode], capture_output=True, text=True, check=True).stdout.split()[0]
        assert int(got) not in (0, 1)


def test_listed_game_title_by_map(modes_binary):
    # (a closed game on a map the player's Halo 2 files have is Halo 2's; an
    # open one, or one on another map, stays Halo 1's)
    words = subprocess.run([str(modes_binary), ""], capture_output=True, text=True, check=True).stdout.split()
    assert [int(word) for word in words[2:]] == [2, 1, 1]


def test_list_prefers_the_advertised_title():
    # (the list's field 29, the title the host advertised, before the map
    # rule, which stays for an older host's or list's line)
    source = (ROOT / "port/linux/src/browser.c").read_text(encoding="utf-8")
    assert 'games.txt?fields=30&coop=1&title=all' in source
    parse = source[source.index("static int parse_game("):source.index("static void update_list(")]
    assert "char *fields[30];" in parse and "while (count < 30)" in parse
    assert parse.index("titles_from_key(fields[28])") < parse.index("listed_title_unsaid(")
    assert ("if (title == TITLE_UNKNOWN || (title == TITLE_HALO1 && (game->version & TITLES_CLOSED_VERSION)))\n"
            "\t\t\ttitle = listed_title_unsaid(") in parse
    # (one that says none, on a map of both Halo 2 and Halo 3, is Halo 2's
    # in every title's copy: one game, one title's lists)
    unsaid = source[source.index("static int listed_title_unsaid("):source.index("static int parse_game(")]
    assert "title_of_listed_game(" in unsaid
    assert "#ifdef HALO_HALO2\n\tif (title == TITLE_HALO3 && halo2_mode_title_has_map(2, map))\n\t\treturn TITLE_HALO2;" in unsaid


def test_listing_says_the_files():
    # (a Halo 2 or Halo 3 game's files, "mcc", "xbox" or "xbox360": an
    # announcement's field older lists ignore, and the list's field 30,
    # read only as one of those; the rows' tags and the same files' line)
    source = (ROOT / "port/linux/src/browser.c").read_text(encoding="utf-8")
    announce = source[source.index("static void announce("):]
    assert 'form_add(form, sizeof(form), "files", browser_files_set(title_current()));' in announce
    # (after the title, and every older field still sent)
    assert announce.index('"title", titles_report_key') < announce.index('"files", browser_files_set')
    parse = source[source.index("static int parse_game("):source.index("static void update_list(")]
    assert "if (count >= 30)" in parse and "fields[29]" in parse
    assert "!strcmp(fields[29], HALO2_FILES_SET_MCC)" in parse
    header = (ROOT / "port/linux/src/halo2_files.h").read_text(encoding="utf-8")
    for line in ('#define HALO2_FILES_SET_MCC "mcc"', '#define HALO2_FILES_SET_XBOX "xbox"',
                 '#define HALO2_FILES_SET_XBOX360 "xbox360"', '#define HALO2_FILES_FOLDER_MCC "maps_halo2_mcc"',
                 '#define HALO2_FILES_FOLDER_XBOX "maps_halo2_xbox"', '#define HALO3_FILES_FOLDER_MCC "maps_halo3_mcc"',
                 '#define HALO3_FILES_FOLDER_XBOX360 "maps_halo3_xbox360"', '#define HALO2_FILES_FOLDER "maps_halo2"',
                 '#define HALO3_FILES_FOLDER "maps_halo3"'):
        assert line in header
    tags = source[source.index("const char *browser_files_tag("):source.index("static void announce(")]
    assert 'return "MCC";' in tags and 'return "Xbox";' in tags and 'return "360";' in tags
    assert "DELTA_CONTENT_OTHER_FILES" in tags
    stubs = (ROOT / "port/linux/game/halo2/h2_port_stubs.c").read_text(encoding="utf-8")
    assert "browser_files_differ(game, TITLE_HALO2, entry->rules" in stubs
    basic = (ROOT / "port/linux/game/halo2/h3_menu_basic.c").read_text(encoding="utf-8")
    assert "browser_files_differ(&games[k], TITLE_HALO3" in basic


def test_back_prompt_names_the_title_it_restarts_in():
    # (after a game of another title or set of files, the back prompt names
    # the pick launcher_title_return starts again in, not always Halo)
    mode = (ROOT / "port/linux/game/halo2_mode.c").read_text(encoding="utf-8")
    ask = mode[mode.index("static void halo2_mode_switch_update("):]
    ask = ask[:ask.index("halo2_mode_switch_answer);")]
    assert "launcher_title_return_name(back, sizeof(back));" in ask
    assert '"Chupathingy restarts in %s."' in ask
    assert "Chupathingy restarts in Halo: Combat Evolved." not in ask
    launcher = (ROOT / "port/linux/src/launcher.c").read_text(encoding="utf-8")
    name = launcher[launcher.index("void launcher_title_return_name("):]
    name = name[:name.index("\n}\n")]
    assert 'getenv("HALO_TITLE_RETURN")' in name
    assert '"Halo: Combat Evolved"' in name and "launcher_title_find(back)" in name and "title->title" in name


def test_folders_by_files_keep_the_older_one():
    # (maps_halo2_mcc / maps_halo2_xbox and maps_halo3_mcc /
    # maps_halo3_xbox360 beside the older single folder, still read; the
    # game's paths name the older folder, translated unless it is the one found)
    files = (ROOT / "port/linux/src/halo2_files.c").read_text(encoding="utf-8")
    assert "{ HALO2_FILES_FOLDER_MCC, HALO2_FILES_FOLDER_XBOX, HALO2_FILES_FOLDER }" in files
    assert "{ HALO3_FILES_FOLDER_MCC, HALO3_FILES_FOLDER_XBOX360, HALO3_FILES_FOLDER }" in files
    assert 'getenv("HALO_FILES_SET")' in files
    xbox = (ROOT / "port/linux/src/xbox_files.c").read_text(encoding="utf-8")
    assert "HALO2_FILES_FOLDER, halo2_files_in_place, halo2_files_folder" in xbox
    assert "HALO3_FILES_FOLDER, halo3_files_in_place, halo3_files_folder" in xbox


def test_each_title_lists_only_its_own_games():
    # (another title's game is closed to this copy, so never shown: no list
    # row of one title leads into another's mode)
    source = (ROOT / "port/linux/src/browser.c").read_text(encoding="utf-8")
    parse = source[source.index("static int parse_game("):source.index("static void update_list(")]
    assert "game->version = (unsigned short)titles_version_for(game->version, title, title_current());" in parse
    assert "halo2_mode_title_playable" not in source and "game->title" not in source
    direct = source[source.index("static int add_direct("):source.index("static int add_direct(") + 4000]
    assert "titles_version_for(listing->version" in direct and "listed_title_unsaid(listing->engine_type" in direct
    screen = (ROOT / "port/linux/game/browser_screen.c").read_text(encoding="utf-8")
    assert "halo2_mode_switch_to_title" not in screen and "game->title" not in screen
    # (and the System Link lists, each title's: network_client_manager.c)
    for path in ("source/interface/ui_widget_game_data_input_functions.c", "port/linux/game/halo2/h2_menu.c",
                 "port/linux/game/halo2/h3_net.c"):
        assert "network_game_client_advertised_game_own_title(" in (ROOT / path).read_text(encoding="utf-8"), path
