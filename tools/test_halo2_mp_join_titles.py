"""A Halo 2 multiplayer game joined from its advertisement
(port/linux/game/titles.c's title_of_advertised_game, map_families.c's names in
the game's protocol, halo2_mode.c's halo2_mode_file_name, network_rules.c's
settings layouts).

A Halo 2 host's map is named lockout@halo2 by the menus' rows, and its
advertisement names it as the protocol does, maps_halo2\\lockout.halo2
(map_family_wire_name). The joiner must read that name back before it asks
whose map it is: taken as it is, the name is no Halo 2 file's, the game is
taken for Halo 1's, its network version keeps the closed bit (41 | 0x8000)
and the host's game settings (13,136 bytes) are "for a different game
layout": the join drops at once.

A host of this release says its title in the advertisement's byte 16, and
that is believed first, whatever the map. The map is asked only of a host
of 0.9.3 (a closed game with our own code's Delta tag, no title said); a
closed game without that tag (an OpenCE host's, a GOAT H1 host's) is
Halo 1's on any map.

Halo 1's games stay as they were: an open game is Halo 1's whatever its map.

The pieces are the game's own, read from their files (no game assets); the
mode's map files are stand-ins (lockout and zanzibar are Halo 2's,
zanzibar and guardian Halo 3's). Needs a C compiler.
"""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
INCLUDE = ROOT / "port" / "linux" / "include"
GAME = ROOT / "port" / "linux" / "game"
FAMILIES = ROOT / "port" / "common" / "content" / "game" / "map_families.c"

STAND_INS = {
    "cseries.h": "typedef int boolean;\n#define TRUE 1\n#define FALSE 0\n#define NONE -1\n"
                 "#define NUMBEROF(array) (sizeof(array) / sizeof(array[0]))\n"
                 "#include <strings.h>\n#define _stricmp strcasecmp\n#define _strnicmp strncasecmp\n",
    "game/game_engine.h": "enum { game_engine_shadowrun = 8 };\n",
    "halo2_mode.h": "int halo2_mode_game(void);\nboolean halo3odst_mode_active(void);\n"
                   "int halo2_mode_title_of_map(char const *map_name);\n",
    "stubbs_mode.h": "boolean stubbs_mode_active(void);\n",
    "shadowrun_mode.h": "boolean shadowrun_mode_active(void);\n",
    "delta.h": "enum { _delta_capability_shadowrun = 31 };\n",
    "halo_map_families.h": "short map_family_from_wire_name(char const *wire, char *map, long size);\n"
                           "void map_family_wire_name(char const *map, char *wire, long size);\n",
}


def extract(path, start, end="\n}\n"):
    text = path.read_text(encoding="utf-8")
    at = text.index(start)
    return text[at:text.index(end, at) + len(end)]


def families_source():
    # (the families' protocol names, the pack names' rule and the two ways
    # of naming, as map_families.c has them; its file table's suffixes only)
    parts = [
        '#include "cseries.h"\n#include <stdio.h>\n#include <string.h>\n',
        "enum { _map_family_xbox, _map_family_custom_edition, _map_family_halomd, _map_family_halo_pc,\n"
        "\t_map_family_pack, NUMBER_OF_MAP_FAMILIES };\n",
        "#define MAP_PACK_ID_LENGTH 8\nenum { MAP_FAMILY_FILE_LENGTH = 64 };\n",
        "static struct { char const *suffix; } const map_families[NUMBER_OF_MAP_FAMILIES] =\n"
        '\t{ { "" }, { "@ce" }, { "@md" }, { "@pc" }, { "" } };\n',
        "boolean map_pack_id_valid(char const *id, long length);\n",
        "boolean map_family_pack_id(char const *map, char *pack, long size);\n",
        extract(FAMILIES, "static struct\n{\n\tchar const *folder;", "};\n"),
        extract(FAMILIES, "short map_family_parse("),
        extract(FAMILIES, "static char const *const reserved_pack_ids[]", ";\n"),
        extract(FAMILIES, "boolean map_pack_id_valid("),
        extract(FAMILIES, "boolean map_family_pack_id("),
        extract(FAMILIES, "void map_family_wire_name("),
        extract(FAMILIES, "short map_family_from_wire_name("),
    ]
    return "\n".join(parts)


# (halo2_mode_title_of_map's question, with halo2_mode.c's own reading of a
# name: a map is the mode's when halo2_mode_file_name finds its file)
PROGRAM = r"""
#include "cseries.h"
#include "titles.h"
#include "halo2_mode.h"
#include "halo_map_families.h"
#include "port/linux/game/network_rules.h"

#include <stdio.h>
#include <string.h>

#define HALO2_MODE_PACK_ID "halo2"
#define HALO3_MODE_PACK_ID "halo3"

int title_current(void);
int title_of_advertised_game(int engine, const unsigned char *reserved, int size, int ours, char const *map_name);

static int game;

int halo2_mode_game(void) { return game; }
boolean halo3odst_mode_active(void) { return FALSE; }
boolean stubbs_mode_active(void) { return FALSE; }
boolean shadowrun_mode_active(void) { return FALSE; }

/* (an MCC Workshop item's map, <file>@<item id>: none is installed here) */
struct halo2_mode_workshop
{
	boolean ok;
	char stem[64];
};

static struct halo2_mode_workshop const *halo2_mode_workshop_map(char const *map_name)
{
	(void)map_name;
	return NULL;
}

FILE_NAME_FUNCTION

static int has(int title, char const *map_name)
{
	char file[64];
	char const *name = halo2_mode_file_name(map_name, file, sizeof(file));

	if (!name)
		return 0;
	if (title == 2)
		return !strcmp(name, "lockout") || !strcmp(name, "zanzibar");
	return !strcmp(name, "zanzibar") || !strcmp(name, "guardian");
}

int halo2_mode_title_of_map(char const *map_name)
{
	if (game == 3)
		return has(3, map_name) ? 3 : has(2, map_name) ? 2 : 0;
	return has(2, map_name) ? 2 : has(3, map_name) ? 3 : 0;
}

int main(int count, char **arguments)
{
	char wire[128];
	unsigned char reserved[0x1A] = { 0 };
	unsigned int advertised, version;
	int title;

	game = count > 1 ? (arguments[1][0] - '0') : 0;
	map_family_wire_name(count > 2 ? arguments[2] : "lockout@halo2", wire, sizeof(wire));
	advertised = (count > 3 ? (unsigned)atoi(arguments[3]) : 41u) | (game ? 0x8000u : 0u);
	/* (the title its host says, byte 16, and whether its Delta tag is our
	code's: a 0.9.3 host by default, ours and none said) */
	reserved[0] = (unsigned char)advertised;
	reserved[1] = (unsigned char)(advertised >> 8);
	reserved[16] = (unsigned char)(count > 4 ? atoi(arguments[4]) : 0);
	title = title_of_advertised_game(2, reserved, (int)sizeof(reserved), count > 5 ? atoi(arguments[5]) : 1, wire);
	version = titles_version_for(advertised, title, title_current());
	printf("%s|%d|%u|%d|%d\n", wire, title, version,
		network_rules_settings_size_taken(version, 13136), network_rules_settings_size_taken(advertised, 13136));
	return 0;
}
"""


def compiler():
    found = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not found:
        pytest.skip("no C compiler")
    return found


@pytest.fixture(scope="module")
def binary(tmp_path_factory):
    folder = tmp_path_factory.mktemp("halo2_mp_join_titles")
    for name, text in STAND_INS.items():
        (folder / name).parent.mkdir(parents=True, exist_ok=True)
        (folder / name).write_text(text)
    shutil.copy(INCLUDE / "titles.h", folder / "titles.h")
    (folder / "families.c").write_text(families_source())
    file_name = extract(GAME / "halo2_mode.c", "static char const *halo2_mode_file_name(")
    (folder / "main.c").write_text("#include <stdlib.h>\n" + PROGRAM.replace("FILE_NAME_FUNCTION", file_name))
    out = folder / "run"
    subprocess.run([compiler(), "-std=gnu11", f"-I{folder}", f"-I{ROOT}", "-o", str(out), str(GAME / "titles.c"), str(folder / "families.c"),
                    str(folder / "main.c"), str(GAME / "network_rules.c")], check=True)
    return out


def run(binary, game, map_name, version=41, said=0, ours=1):
    text = subprocess.run([str(binary), str(game), map_name, str(version), str(said), str(ours)],
                          capture_output=True, text=True, check=True).stdout.strip()
    wire, title, version, newer, closed = text.split("|")
    return wire, int(title), int(version), int(newer), int(closed)


def test_a_halo2_host_names_its_map_as_the_protocol_does(binary):
    wire, _, _, _, _ = run(binary, 2, "lockout@halo2")
    assert wire == "maps_halo2\\lockout.halo2"


def test_a_halo2_copy_joins_a_halo2_hosts_game(binary):
    # (the game Halo 2's, the closed bit off: 41, whose settings are
    # 13,136 bytes)
    _, title, version, newer, _ = run(binary, 2, "lockout@halo2")
    assert title == 2
    assert version == 41
    assert newer == 1


def test_the_layout_the_join_dropped_at(binary):
    # (the version a joiner kept when it took the game for Halo 1's, 41 with
    # the closed bit, has no layout: the host's 13,136 bytes were refused)
    _, _, _, _, closed = run(binary, 2, "lockout@halo2")
    assert closed == 0


def test_a_bare_map_name_is_as_before(binary):
    _, title, version, newer, _ = run(binary, 2, "lockout")
    assert title == 2 and version == 41 and newer == 1


def test_a_halo3_copy_reads_its_own_and_halo2s(binary):
    _, title, version, _, _ = run(binary, 3, "guardian@halo3")
    assert title == 3 and version == 41
    # (zanzibar is both games': Halo 3 mode takes it for its own)
    _, title, _, _, _ = run(binary, 3, "zanzibar@halo3")
    assert title == 3


def test_halo1_games_are_as_before(binary):
    # (a Halo 1 copy: an open game on any name is Halo 1's, its version as
    # it was advertised, and Custom Edition's protocol names stay theirs)
    _, title, version, _, _ = run(binary, 0, "lockout@halo2", 44)
    assert title == 1 and version == 44
    wire, title, version, _, _ = run(binary, 0, "putput@ce", 44)
    assert wire == "custom_maps\\putput" and title == 1 and version == 44
    wire, title, _, _, _ = run(binary, 0, "bloodgulch", 44)
    assert wire == "bloodgulch" and title == 1


def test_another_titles_game_is_closed(binary):
    # (a Halo 1 map's closed game seen from Halo 2 mode: not Halo 2's)
    _, title, version, _, _ = run(binary, 2, "bloodgulch")
    assert title == 1
    assert version & 0x8000


def test_a_said_title_comes_before_the_map(binary):
    # (this release's hosts say their title: a Halo 3 game on zanzibar,
    # which both games have, is Halo 3's in Halo 2 mode too, so closed there)
    _, title, version, _, _ = run(binary, 2, "zanzibar@halo3", said=3)
    assert title == 3 and version & 0x8000
    _, title, version, _, _ = run(binary, 3, "zanzibar@halo3", said=3)
    assert title == 3 and version == 41
    _, title, version, _, _ = run(binary, 2, "lockout@halo2", said=2, ours=0)
    assert title == 2 and version == 41


def test_a_closed_game_of_another_code_is_halo1s_on_any_map(binary):
    # (no Delta tag of ours and no title said: an OpenCE or GOAT H1 host's
    # closed game is Halo 1's, never guessed from the map's name)
    for game in (0, 2, 3):
        for name in ("lockout", "zanzibar", "guardian"):
            _, title, version, _, _ = run(binary, game, name, said=0, ours=0)
            assert title == 1, (game, name)
            if game:
                assert version & 0x8000
