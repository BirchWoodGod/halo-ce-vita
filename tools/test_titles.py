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
- a listed or advertised game's title is the one its host says (the list's
  field 29, the internet listing's stamp byte 7, the LAN advertisement's
  reserved byte 16), never guessed from its map's name: a Halo 1 game on
  coldstorage, avalanche, chillout, sidewinder, zanzibar or lockout, closed
  or not, is Halo 1's in
  every title's lists (#3406). The one guess left is for 0.9.3's Halo 2 and
  Halo 3 hosts, which say no title: a closed advertisement with our own
  code's Delta tag;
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

	/* (what a host says of its title: Halo 2's and Halo 3's number; 0 from
	Halo 1's, so its advertisement and listing are what they were) */
	CHECK(titles_said_number(TITLE_HALO2) == 2 && titles_said_number(TITLE_HALO3) == 3, "Ark hosts say their title");
	CHECK(!titles_said_number(TITLE_HALO1) && !titles_said_number(TITLE_UNKNOWN) && !titles_said_number(TITLE_STUBBS) &&
		!titles_said_number(TITLE_SHADOWRUN) && !titles_said_number(TITLE_HALO3ODST), "every other host says none");
	CHECK(TITLES_ADVERTISED_TITLE_OFFSET == 16 && TITLES_ADVERTISED_RESERVED_SIZE == 26 && TITLES_LISTING_STAMP_TITLE == 7,
		"the bytes the registry gives");
	CHECK(titles_said_title(2) == TITLE_HALO2 && titles_said_title(3) == TITLE_HALO3 && titles_said_title(0) == TITLE_UNKNOWN &&
		titles_said_title(1) == TITLE_UNKNOWN && titles_said_title(5) == TITLE_UNKNOWN && titles_said_title(255) == TITLE_UNKNOWN,
		"only Ark's numbers are read");
	CHECK(titles_of_listing(TITLE_UNKNOWN, 2, 0) == TITLE_HALO1 && titles_of_listing(TITLE_UNKNOWN, 8, 0) == TITLE_SHADOWRUN &&
		titles_of_listing(TITLE_HALO3, 2, 0) == TITLE_HALO3 && titles_of_listing(TITLE_HALO1, 8, 0) == TITLE_HALO1,
		"a said title first, else the engine");
	{
		unsigned char reserved[26] = { 0x2c, 0x80 };

		CHECK(titles_advertised_said(reserved, 26) == TITLE_UNKNOWN, "no title said");
		reserved[16] = 3;
		CHECK(titles_advertised_said(reserved, 26) == TITLE_HALO3, "byte 16 says Halo 3");
		CHECK(titles_advertised_said(reserved, 25) == TITLE_UNKNOWN && titles_advertised_said(0, 26) == TITLE_UNKNOWN,
			"too short, none");
		reserved[0] = 0x70;
		reserved[1] = 0xff;
		CHECK(titles_advertised_said(reserved, 26) == TITLE_UNKNOWN, "Content Evolved's bytes are its own");
	}
	printf("%s\n", failures ? "FAILED" : "PASS");
	return failures != 0;
}
"""

# titles.c alone, with stand-ins for the modes it asks (its headers' names)
STAND_INS = {
    "cseries.h": "typedef int boolean;\n#define TRUE 1\n#define FALSE 0\n",
    "game/game_engine.h": "enum { game_engine_shadowrun = 8 };\n",
    "halo2_mode.h": "int halo2_mode_game(void);\nboolean halo3odst_mode_active(void);\n"
                   "int halo2_mode_title_of_map(char const *map_name);\n",
    "stubbs_mode.h": "boolean stubbs_mode_active(void);\n",
    "shadowrun_mode.h": "boolean shadowrun_mode_active(void);\n",
    "delta.h": "enum { _delta_capability_shadowrun = 31 };\n",
    "halo_map_families.h": "short map_family_from_wire_name(char const *wire, char *map, long size);\n",
}

# the maps of #3406: Halo 3's and Halo 2's names, which Halo 1 maps have too
# (Halo 3's Cold Storage and Avalanche are chillout and sidewinder, the
# names of two of Halo 1's own maps)
LIKE_NAMED = {"coldstorage": 3, "avalanche": 3, "chillout": 3, "sidewinder": 3, "zanzibar": 2, "lockout": 2}

MODES_PROGRAM = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int title_current(void);
unsigned int title_advertised_version(unsigned int version);
int title_of_advertised_game(int engine, const unsigned char *reserved, int size, int ours, char const *map_name);

static const char *mode;

int halo2_mode_game(void) { return !strcmp(mode, "h2") ? 2 : !strcmp(mode, "h2h3") || !strcmp(mode, "odst") ? 3 : 0; }
int halo3odst_mode_active(void) { return !strcmp(mode, "odst"); }
/* (this copy's Halo 2 and Halo 3 files: zanzibar and lockout Halo 2's; coldstorage, avalanche, chillout and
sidewinder Halo 3's) */
int halo2_mode_title_of_map(char const *map_name)
{
	return !strcmp(map_name, "zanzibar") || !strcmp(map_name, "lockout") ? 2 :
		!strcmp(map_name, "coldstorage") || !strcmp(map_name, "avalanche") || !strcmp(map_name, "chillout") ||
		!strcmp(map_name, "sidewinder") ? 3 : 0;
}
int stubbs_mode_active(void) { return !strcmp(mode, "stubbs"); }
int shadowrun_mode_active(void) { return !strcmp(mode, "s"); }
/* (its maps' names as they are: tools/test_halo2_mp_join_titles.py reads the protocol's) */
short map_family_from_wire_name(char const *wire, char *map, long size) { snprintf(map, (size_t)size, "%s", wire); return 0; }

/* an advertisement's title: its version, the title said in byte 16, whether its Delta tag is our code's */
static int advertised(unsigned int version, int said, int ours, char const *map_name)
{
	unsigned char reserved[0x1A] = { 0 };

	reserved[0] = (unsigned char)version;
	reserved[1] = (unsigned char)(version >> 8);
	reserved[16] = (unsigned char)said;
	return title_of_advertised_game(2, reserved, (int)sizeof(reserved), ours, map_name);
}

int main(int count, char **arguments)
{
	mode = count > 1 ? arguments[1] : "";
	/* (run MODE VERSION SAID OURS MAP: one advertisement's title) */
	if (count > 5)
	{
		printf("%d\n", advertised((unsigned)atoi(arguments[2]), atoi(arguments[3]), atoi(arguments[4]), arguments[5]));
		return 0;
	}
	printf("%d %u %d %d %d\n", title_current(), title_advertised_version(44),
		advertised(44 | 0x8000, 0, 1, "zanzibar"), advertised(44, 0, 1, "zanzibar"),
		advertised(44 | 0x8000, 0, 1, "bloodgulch"));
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
    ("stubbs", 4), ("s", 5), ("h2", 2), ("h2h3", 3), ("odst", 6),
])
def test_each_mode_has_its_title(modes_binary, mode, title):
    got, advertised, *_ = subprocess.run([str(modes_binary), mode], capture_output=True, text=True,
                                         check=True).stdout.split()
    assert int(got) == title
    # (and only Halo 1 advertises its number open: Halo 2's, Stubbs and
    # Shadowrun hosts are never taken for Halo games)
    assert int(advertised) == (44 if title == 1 else 44 | 0x8000)


def test_halo2_mode_is_never_halo1(modes_binary):
    for mode in ("h2", "h2h3", "odst"):
        got = subprocess.run([str(modes_binary), mode], capture_output=True, text=True, check=True).stdout.split()[0]
        assert int(got) not in (0, 1)


def advertised_title(binary, version, said, ours, map_name, mode=""):
    return int(subprocess.run([str(binary), mode, str(version), str(said), str(ours), map_name], capture_output=True,
                              text=True, check=True).stdout)


@pytest.mark.parametrize("mode", ["", "h2", "h2h3"])
@pytest.mark.parametrize("map_name", sorted(LIKE_NAMED))
def test_a_halo1_game_on_a_like_named_map_is_halo1s(modes_binary, mode, map_name):
    # (#3406: an OpenCE host's or a GOAT H1 host's game, with or without the
    # closed bit, says no title and has no Delta tag of ours: Halo 1's on a
    # map this copy has as Halo 2's or Halo 3's, in every title's copy)
    for version in (44, 44 | 0x8000, 46, 41 | 0x8000):
        assert advertised_title(modes_binary, version, 0, 0, map_name, mode) == 1, version
    # (and one of our own Halo 1 hosts, which never sets the closed bit)
    assert advertised_title(modes_binary, 44, 0, 1, map_name, mode) == 1


@pytest.mark.parametrize("map_name", sorted(LIKE_NAMED) + ["bloodgulch", "guardian"])
def test_a_said_title_is_believed_on_any_map(modes_binary, map_name):
    # (a Halo 2 or Halo 3 host of this release says its title: that one,
    # whatever its map, its tag or the maps this copy has; a Halo 3 game on
    # zanzibar is Halo 3's)
    for said in (2, 3):
        for ours in (0, 1):
            assert advertised_title(modes_binary, 44 | 0x8000, said, ours, map_name) == said
    # (a number that is no listed title's says none)
    assert advertised_title(modes_binary, 44 | 0x8000, 9, 0, map_name) == 1
    # (and another project's layout, 0xFF00 on, says no title in byte 16)
    assert advertised_title(modes_binary, 0xFF70, 3, 0, map_name) == 1


def test_a_halo3_odst_or_stubbs_number_is_not_a_listed_title(modes_binary):
    for said in (1, 4, 5, 6, 7):
        assert advertised_title(modes_binary, 44 | 0x8000, said, 0, "coldstorage") == 1


def test_an_older_ark_host_is_told_by_its_map(modes_binary):
    # (0.9.3's Halo 2 and Halo 3 hosts say no title: a closed game with our
    # own code's Delta tag is the title whose maps this copy has its map
    # among, until they are gone; an open one, or one on another map, stays
    # Halo 1's)
    words = subprocess.run([str(modes_binary), ""], capture_output=True, text=True, check=True).stdout.split()
    assert [int(word) for word in words[2:]] == [2, 1, 1]
    for map_name, title in LIKE_NAMED.items():
        assert advertised_title(modes_binary, 44 | 0x8000, 0, 1, map_name) == title
        assert advertised_title(modes_binary, 44, 0, 1, map_name) == 1


# (browser.c's parse_game, its title's part, as the game list reads a line of
# /v1/games.txt?fields=30: the fields it reads, a game's own)
LIST_PROGRAM = r"""
#include "titles.h"
#include "game_list_rules.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HALO2_FILES_SET_MCC "mcc"
#define HALO2_FILES_SET_XBOX "xbox"
#define HALO2_FILES_SET_XBOX360 "xbox360"

struct browser_game { char map[64]; short engine; unsigned short version; unsigned long capabilities; char files[16]; };

static int own;
int title_current(void) { return own; }

/* one line's fields 28 and 29 (the title and the files), and the game's map, engine, version and capabilities */
static unsigned short listed(int own_title, int count, char *title_key, const char *map, unsigned int version, unsigned long capabilities)
{
	struct browser_game game_record, *game = &game_record;
	char *fields[30];
	char files[] = "mcc";
	int index;

	own = own_title;
	for (index = 0; index < 30; index++)
		fields[index] = "";
	fields[28] = title_key;
	fields[29] = files;
	memset(game, 0, sizeof(*game));
	snprintf(game->map, sizeof(game->map), "%s", map);
	game->engine = 2;
	game->version = (unsigned short)version;
	game->capabilities = capabilities;
	TITLE_BLOCK
	return game->version;
}

int main(int count, char **arguments)
{
	/* (run OWN COUNT KEY MAP VERSION: the version the list keeps, closed bit and all) */
	char key[32];

	snprintf(key, sizeof(key), "%s", strcmp(arguments[3], "-") ? arguments[3] : "");
	printf("%u\n", listed(atoi(arguments[1]), atoi(arguments[2]), key, arguments[4], (unsigned)atoi(arguments[5]), 0x7ffbfc1ful));
	return 0;
}
"""


@pytest.fixture(scope="module")
def list_binary(tmp_path_factory):
    folder = tmp_path_factory.mktemp("titles_list")
    source = (ROOT / "port/linux/src/browser.c").read_text(encoding="utf-8")
    parse = source[source.index("static int parse_game("):source.index("static void update_list(")]
    start = parse.index("\t/* (each title its own list:")
    block = parse[start:parse.index("\t/* (then an Xbox map pack's map's name", start)]
    shutil.copy(INCLUDE / "titles.h", folder / "titles.h")
    shutil.copy(ROOT / "port" / "linux" / "src" / "game_list_rules.h", folder / "game_list_rules.h")
    (folder / "list.c").write_text(LIST_PROGRAM.replace("TITLE_BLOCK", block))
    binary = folder / "list"
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Werror", "-Wno-unused-variable", f"-I{folder}", "-o",
                    str(binary), str(folder / "list.c")], check=True)
    return binary


def list_version(binary, own, key, map_name, version, count=30):
    return int(subprocess.run([str(binary), str(own), str(count), key or "-", map_name, str(version)],
                              capture_output=True, text=True, check=True).stdout)


@pytest.mark.parametrize("map_name", sorted(LIKE_NAMED))
def test_the_list_keeps_a_halo1_game_in_halo1s_list(list_binary, map_name):
    # (#3406: a list line that names no title, on a Halo 2 or Halo 3 map's
    # name, closed or not: Halo 1's. Halo 3's and Halo 2's lists never show
    # it (closed to them); Halo 1's shows the open one as it came, and a
    # closed one, a GOAT H1 host's, stays closed)
    for count in (29, 30, 22):
        for key in ("", "halo1"):
            assert list_version(list_binary, 1, key, map_name, 44, count) == 44
            assert list_version(list_binary, 1, key, map_name, 44 | 0x8000, count) == 44 | 0x8000
            for own in (2, 3):
                assert list_version(list_binary, own, key, map_name, 44, count) & 0x8000
                assert list_version(list_binary, own, key, map_name, 44 | 0x8000, count) & 0x8000


@pytest.mark.parametrize("map_name", sorted(LIKE_NAMED) + ["bloodgulch"])
def test_the_list_believes_a_halo2_or_halo3_title(list_binary, map_name):
    # (a Halo 2 or Halo 3 server's line says its title: its own title's list
    # takes the closed bit off, every other title's keeps it closed)
    for key, title in (("halo2", 2), ("halo3", 3)):
        for own in (1, 2, 3):
            version = list_version(list_binary, own, key, map_name, 44 | 0x8000)
            assert version == (44 if own == title else 44 | 0x8000), (key, own)


def test_the_list_reads_no_title_from_a_map():
    source = (ROOT / "port/linux/src/browser.c").read_text(encoding="utf-8")
    assert 'games.txt?fields=30&coop=1&title=all' in source
    parse = source[source.index("static int parse_game("):source.index("static void update_list(")]
    assert "char *fields[30];" in parse and "while (count < 30)" in parse
    assert parse.index("titles_from_key(fields[28])") < parse.index("title = titles_of_listing(title, game->engine, game->capabilities);")
    for gone in ("listed_title_unsaid", "title_of_listed_game", "halo2_mode_title_has_map", "title_of_advertised_game"):
        assert gone not in source, gone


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
    # (the lists show the set as a tag alone; the join's own check says when it can't be joined)
    stubs = (ROOT / "port/linux/game/halo2/h2_port_stubs.c").read_text(encoding="utf-8")
    assert "browser_files_tag(game->files)" in stubs
    basic = (ROOT / "port/linux/game/halo2/h3_menu_basic.c").read_text(encoding="utf-8")
    assert "browser_files_tag(games[k].files)" in basic


def test_halo3_lists_ask_a_locked_games_password_and_say_refusals():
    # (a game with a password is listed locked: both Halo 3 front ends ask for it on a line of their
    # own and join with the invite it opens; a host's refusal is said on the list)
    net = (ROOT / "port/linux/game/halo2/h3_net.c").read_text(encoding="utf-8")
    attempt = net[net.rindex("int h3_net_password_try("):]
    attempt = attempt[:attempt.index("\n}\n")]
    assert "browser_unlock_game(password->invite, password->text, code, (int)size)" in attempt
    assert "h3_net_password_close(password);" in attempt
    close = net[net.rindex("void h3_net_password_close("):]
    assert "memset(password, 0, sizeof(*password));" in close[:close.index("\n}\n")]
    assert 'platform_log("h3 net: the host refused the join (%s)", network_game_client_refusal());' in net
    basic = (ROOT / "port/linux/game/halo2/h3_menu_basic.c").read_text(encoding="utf-8")
    live = (ROOT / "port/linux/game/halo2/h3_menu_net.inc").read_text(encoding="utf-8")
    for text, state in ((basic, "basic.password"), (live, "h3o.password")):
        assert f"h3_net_password_open(&{state}, " in text
        assert f"h3_net_password_try(&{state}, code, sizeof(code))" in text
        assert "games[k].joins_locked || games[k].locked" not in text
    assert "online_join(row, code);" in basic and "h3o_online_join_invite(locked, code);" in live
    gone = basic[basic.index("if ((basic.online_lobby || basic.direct_lobby) && online_offered())"):]
    gone = gone[:gone.index("else")]
    assert "h3_net_join_refusal()" in gone and "screen_open(direct ? _basic_screen_direct : _basic_screen_online);" in gone
    refusal = net[net.rindex("char const *h3_net_join_refusal(void)\n{"):]
    assert "network_game_client_refusal()" in refusal[:refusal.index("\n}\n")]
    assert "halo2_mode_join_refusal()" in refusal[:refusal.index("\n}\n")]


def test_halo3_hosts_a_listed_game_as_halo1_menus_do():
    # (a game hosted for the game list from either Halo 3 front end is announced with the two calls this
    # engine's own menus make; a System Link or Local game is never left listed)
    net = (ROOT / "port/linux/game/halo2/h3_net.c").read_text(encoding="utf-8")
    host = net[net.index("boolean h3_net_host(short mode, struct h3_net_game const *game)\n{"):]
    host = host[:host.index("\n}\n")]
    assert "if (listed)\n\t\tp2p_set_hosting_allowed(TRUE);\n\tp2p_set_hosting_public(FALSE);" in host
    # (public once the lobby's game is on the server, so the list never shows the front end's own level)
    update = net[net.index("void h3_net_update(void)\n{"):]
    public = update[update.index("if (h3n.for_list && !h3n.list_public && h3n.game_set"):]
    assert 'p2p_set_hosting_public(config_boolean("network.host_public"));' in public[:public.index("\n\t\t}\n")]
    widgets = (ROOT / "source/interface/ui_widget_event_handler_functions.c").read_text(encoding="utf-8")
    assert 'p2p_set_hosting_public(config_boolean("network.host_public"));' in widgets
    leave = net[net.index("void h3_net_leave(char const *why)\n{"):]
    assert "p2p_set_hosting_public(FALSE);" in leave[:leave.index("\n}\n")]
    assert "browser_host_listing(&status)" in net
    basic = (ROOT / "port/linux/game/halo2/h3_menu_basic.c").read_text(encoding="utf-8")
    live = (ROOT / "port/linux/game/halo2/h3_menu.c").read_text(encoding="utf-8")
    # (HOST GAME with no network: a local lobby, BirchWood's host-offline)
    assert ("h3_net_host(focus == _basic_main_host_online ? H3_NET_LISTED : network ? H3_NET_SYSTEM_LINK : H3_NET_LOCAL, "
            "&game)") in basic
    assert "h3_net_host(H3_NET_LISTED, &game)" in live
    for text in (basic, live):
        assert "h3_net_listing_line()" in text


def test_halo3_joins_by_address_through_its_front_ends():
    # (DIRECT IP in both Halo 3 front ends and the command line's --connect go through direct_join.c, which
    # hands the join to Halo 3's lobby; the typed address is never logged)
    direct = (ROOT / "port/linux/game/direct_join.c").read_text(encoding="utf-8")
    joined = direct[direct.index("static void joined(void)\n{"):]
    joined = joined[:joined.index("\n}\n")]
    assert joined.index("h3_net_address_joined();") < joined.index("ui_widgets_close_all();")
    assert "if (h3_net_front_end_ready())" in joined
    command = direct[direct.index("static void command_line_connect(void)\n{"):]
    command = command[:command.index("\n}\n")]
    assert "halo2_mode_front_end_joins()" in command and "h3_net_join_address(address)" in command
    net = (ROOT / "port/linux/game/halo2/h3_net.c").read_text(encoding="utf-8")
    begin = net[net.index("static boolean address_begin(char const *text, short saved)\n{"):]
    begin = begin[:begin.index("\n}\n")]
    assert "direct_join_start(text)" in begin and "direct_join_saved_start(saved)" in begin
    assert "%s\", text" not in begin and "text)" not in begin.split("platform_log", 1)[1].split(";", 1)[0]
    basic = (ROOT / "port/linux/game/halo2/h3_menu_basic.c").read_text(encoding="utf-8")
    live = (ROOT / "port/linux/game/halo2/h3_menu.c").read_text(encoding="utf-8")
    assert "h3_net_join_address(basic.address.text)" in basic and "h3_net_join_address(h3o.address.text)" in live
    for text in (basic, live):
        assert "h3_net_join_saved((short)(focus - 1))" in text
        assert "h3_net_joined_by_address()" in text
    mode = (ROOT / "port/linux/game/halo2_mode.c").read_text(encoding="utf-8")
    assert "direct_join_command_line_pending() && !halo2_mode_front_end_joins()" in mode


def test_halo3_says_a_refused_join_in_its_own_dialog():
    # (Halo 3 mode with its front end: no system message box for a refused join; the reason goes to the
    # front end's dialog. Every other mode keeps the message box)
    mode = (ROOT / "port/linux/game/halo2_mode.c").read_text(encoding="utf-8")
    message = mode[mode.index("boolean halo2_mode_join_message(char const *text)\n{"):]
    message = message[:message.index("\n}\n")]
    assert "!halo2_mode_front_end_joins()" in message and "h3_net_refused_say(text);" in message
    assert "platform_show_message" not in message
    joins = mode[mode.index("boolean halo2_mode_front_end_joins(void)\n{"):]
    assert "halo2_mode_game() == 3" in joins[:joins.index("\n}\n")]
    assert mode.count("if (!halo2_mode_join_message(message))\n") == 2
    stamp = (ROOT / "port/linux/game/halo2/h2_net_stamp.c").read_text(encoding="utf-8")
    assert "else if (!halo2_mode_join_message(text))\n\t\tplatform_show_message(JOIN_FAILED_TITLE, text);" in stamp
    client = (ROOT / "source/networking/network_client_manager.c").read_text(encoding="utf-8")
    shown = [line for line in client.splitlines() if "platform_show_message(JOIN_FAILED_TITLE" in line]
    hooks = [line for line in client.splitlines() if "halo2_mode_join_message(" in line]
    assert len(shown) == 3 and len(hooks) == 3
    for line in hooks:
        assert line.strip().startswith("HALO2(if (!(HALO2_MODE() && halo2_mode_join_message(")
    basic = (ROOT / "port/linux/game/halo2/h3_menu_basic.c").read_text(encoding="utf-8")
    live = (ROOT / "port/linux/game/halo2/h3_menu.c").read_text(encoding="utf-8")
    assert "h3_net_refused_take(basic.dialog, sizeof(basic.dialog))" in basic
    assert "h3_net_refused_take(h3o.refusal, sizeof(h3o.refusal))" in live
    assert "JOIN_FAILED_TITLE" in basic and "JOIN_FAILED_TITLE" in live


def test_halo3_waits_for_an_invites_host_that_is_loading():
    # (a host that the tunnel reaches but that sends no advertisement is loading a level: its invite's join waits
    # for it rather than giving up at the invite's 45 s)
    net = (ROOT / "port/linux/game/halo2/h3_net.c").read_text(encoding="utf-8")
    reached = net[net.index("static boolean invite_host_reached(void)\n{"):]
    assert "p2p_join_failure() == 0" in reached[:reached.index("\n}\n")]
    update = net[net.index("void h3_net_update(void)\n{"):]
    assert "advertised <= 0 && h3n.invite_frame_at" in update and "invite_host_reached()" in update
    assert "elapsed - MIN(silent, elapsed) > limit || (h3n.invite[0] && elapsed > H3_NET_INVITE_LOADING_MS)" in update


def test_back_prompt_names_the_title_it_restarts_in():
    # (after a game of another title or set of files, the back prompt names
    # the pick launcher_title_return starts again in, not always Halo)
    mode = (ROOT / "port/linux/game/halo2_mode.c").read_text(encoding="utf-8")
    ask = mode[mode.index("static void halo2_mode_switch_update("):]
    ask = ask[:ask.index("halo2_mode_switch_answer);")]
    assert "launcher_title_return_name(back, sizeof(back));" in ask
    assert '"Chupathingy restarts in %s."' in ask
    assert "Chupathingy restarts in Halo: Combat Evolved." not in ask
    launcher = (ROOT / "port/common/ui/host/launcher.c").read_text(encoding="utf-8")
    name = launcher[launcher.index("void launcher_title_return_name("):]
    name = name[:name.index("\n}\n")]
    assert 'getenv("HALO_TITLE_RETURN")' in name
    assert '"Halo: Combat Evolved"' in name and "launcher_title_find(back)" in name and "title->title" in name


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
    assert "titles_version_for(listing->version" in direct
    assert "titles_of_listing(titles_said_title(listing->title), listing->engine_type, 0)" in direct
    screen = (ROOT / "port/linux/game/browser_screen.c").read_text(encoding="utf-8")
    assert "halo2_mode_switch_to_title" not in screen and "game->title" not in screen
    # (and the System Link lists, each title's: network_client_manager.c)
    for path in ("source/interface/ui_widget_game_data_input_functions.c", "port/linux/game/halo2/h2_menu.c",
                 "port/linux/game/halo2/h3_net.c"):
        assert "network_game_client_advertised_game_own_title(" in (ROOT / path).read_text(encoding="utf-8"), path


def test_an_ark_host_says_its_title_where_halo1_says_none():
    # (the LAN advertisement's byte 16, after the Delta tag and the old
    # layout are written, only past the old layout's wire text; the internet
    # listing's stamp byte 7; Halo 1's hosts write neither)
    server = (ROOT / "source/networking/network_server_message_handler.c").read_text(encoding="utf-8")
    advertise = server[server.index("delta_peer_advertised_wire(advertisement.reserved"):]
    advertise = advertise[:advertise.index("#endif")]
    assert ("if (titles_said_number(title_current()) &&\n\t\t\t\t!advertisement.reserved[TITLES_ADVERTISED_TITLE_OFFSET - 1])"
            in advertise)
    assert "advertisement.reserved[TITLES_ADVERTISED_TITLE_OFFSET] = (byte)titles_said_number(title_current());" in advertise
    delta = (ROOT / "port/linux/include/delta.h").read_text(encoding="utf-8")
    assert "#define DELTA_ADVERTISED_TAG_OFFSET (DELTA_ADVERTISED_RESERVED_SIZE - DELTA_ADVERTISED_TAG_SIZE)" in delta
    assert "#define DELTA_ADVERTISED_RESERVED_SIZE 0x1A" in delta and "#define DELTA_ADVERTISED_TAG_SIZE 9" in delta
    lobby = (ROOT / "port/linux/src/p2p_lobby.c").read_text(encoding="utf-8")
    assert "STAMP_TITLE = TITLES_LISTING_STAMP_TITLE," in lobby
    assert "bytes[size + STAMP_TITLE] = (unsigned char)titles_said_number(title_current());" in lobby
    read = lobby[lobby.index("static int listing_read("):lobby.index("static int listing_signed(")]
    assert "listing->title = titles_said_title(bytes[offset + STAMP_TITLE]);" in read
    assert "titles_of_listing(listing->title, listing->engine_type, 0), title_current());" in read
    assert "titles_listed_title(" not in read
    # (the join and the System Link lists read the advertisement's title the same way)
    manager = (ROOT / "source/networking/network_client_manager.c").read_text(encoding="utf-8")
    assert manager.count("network_game_client_advertised_title(") == 4
    assert "title_of_advertised_game((int)engine, reserved, TITLES_ADVERTISED_RESERVED_SIZE, ours, map_name)" in manager
