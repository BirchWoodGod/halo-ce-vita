"""Halo 2 network co-op games and Halo 1's (port/linux/game/titles.c's
title_of_advertised_game,
halo2_mode.c's halo2_mode_title_of_map, h2_campaign.c's level names).

A Halo 2 campaign level's co-op game is named as Halo 2's, so a Halo 2 copy
joins it. Halo 1's games stay as they were:

- a Halo 1 host advertises its network version open (44), as before, and an
  open game is Halo 1's on any map, a Halo 2 level's name too;
- a Halo 2 host's co-op game is closed, so a Halo copy's list (ours or
  OpenCE's, which hide the closed bit) never shows it, and joined by its
  address it is refused with a plain line ("This is a Project Ark (Halo 2) game.");
- no Halo 1 campaign level has a Halo 2 level's name;
- the join accepts a campaign level only in Halo 2 mode, from the player's
  own files.

Needs a C compiler; no game assets.
"""

import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
INCLUDE = ROOT / "port" / "linux" / "include"
GAME = ROOT / "port" / "linux" / "game"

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

# (halo2_mode_title_of_map as it now reads a co-op game's level: a Halo 2
# campaign level's scenario path is Halo 2's)
PROGRAM = r"""
#include "titles.h"
#include "game_list_rules.h"

#include <stdio.h>
#include <string.h>

int title_current(void);
unsigned int title_advertised_version(unsigned int version);
int title_of_advertised_game(int engine, const unsigned char *reserved, int size, int ours, char const *map_name);
#define CAIRO "scenarios\\solo\\01b_spacestation\\01b_spacestation"

/* (an advertisement's reserved bytes: its version, and the title said in
byte 16 by this release's hosts; none from 0.9.3's) */
static int advertised_title(unsigned int version, int said, int ours)
{
	unsigned char reserved[0x1A] = { 0 };

	reserved[0] = (unsigned char)version;
	reserved[1] = (unsigned char)(version >> 8);
	reserved[16] = (unsigned char)said;
	return title_of_advertised_game(2, reserved, (int)sizeof(reserved), ours, CAIRO);
}

static const char *mode;

int halo2_mode_game(void) { return !strcmp(mode, "h2") ? 2 : 0; }
int halo3odst_mode_active(void) { return 0; }
int halo2_mode_title_of_map(char const *map_name) { return strstr(map_name, "01b_spacestation") ? 2 : 0; }
int stubbs_mode_active(void) { return 0; }
int shadowrun_mode_active(void) { return 0; }
/* (its maps' names as they are: tools/test_halo2_mp_join_titles.py reads the protocol's) */
short map_family_from_wire_name(char const *wire, char *map, long size) { snprintf(map, (size_t)size, "%s", wire); return 0; }

int main(int count, char **arguments)
{
	unsigned int advertised;
	int title;

	mode = count > 1 ? arguments[1] : "";
	advertised = title_advertised_version(44);
	/* (this release's host says its title; 0.9.3's, with our tag, by its level) */
	title = advertised_title(advertised, mode[0] ? 2 : 0, 0);
	if (advertised_title(advertised, 0, 1) != title)
		return 1;
	printf("%d %u %d %d %d \"%s\"\n", title_current(), advertised, title,
		advertised_title(44, 0, 1),
		game_list_joinable(titles_version_for(advertised, title, TITLE_HALO1), 1, 29, 44),
		titles_name(title));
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
    folder = tmp_path_factory.mktemp("halo2_coop_titles")
    for name, text in STAND_INS.items():
        (folder / name).parent.mkdir(parents=True, exist_ok=True)
        (folder / name).write_text(text)
    shutil.copy(INCLUDE / "titles.h", folder / "titles.h")
    shutil.copy(ROOT / "port" / "linux" / "src" / "game_list_rules.h", folder / "game_list_rules.h")
    (folder / "main.c").write_text(PROGRAM)
    out = folder / "run"
    subprocess.run([compiler(), "-std=gnu11", f"-I{folder}", "-o", str(out),
                    str(GAME / "titles.c"), str(folder / "main.c")], check=True)
    return out


def run(binary, mode):
    text = subprocess.run([str(binary), mode], capture_output=True, text=True, check=True).stdout
    words = text.split(" ", 5)
    return [int(word) for word in words[:5]], words[5].strip().strip('"')


def test_a_halo1_host_is_as_before(binary):
    # (a Halo 1 copy's co-op game: advertised open, and Halo 1's even on a
    # level with a Halo 2 level's name)
    (current, advertised, title, open_title, _), _ = run(binary, "")
    assert current == 1 and advertised == 44
    assert title == 1 and open_title == 1


def test_a_halo2_coop_game_is_halo2s(binary):
    (current, advertised, title, open_title, shown), name = run(binary, "h2")
    assert current == 2 and advertised == 44 | 0x8000
    assert title == 2
    # (an open game on that level is still Halo 1's)
    assert open_title == 1
    # (a Halo copy's list hides it, and joined by address the refusal is a
    # plain line: network_client_manager.c's "This is a %s game.")
    assert not shown
    assert name == "Project Ark (Halo 2)"
    manager = (ROOT / "source" / "networking" / "network_client_manager.c").read_text(encoding="utf-8")
    assert 'csprintf(reason, "This is a %s game.", titles_name(title));' in manager


def halo2_levels():
    source = (GAME / "halo2" / "h2_campaign.c").read_text(encoding="utf-8")
    block = source[source.index("h2_campaign_levels[] ="):]
    block = block[:block.index("};")]
    return set(re.findall(r'"([^"]+)"', block))


def test_no_halo1_level_has_a_halo2_name():
    levels = halo2_levels()
    assert "01b_spacestation" in levels and len(levels) == 15
    halo1 = {"a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"}
    assert not levels & halo1
    assert not any(level.startswith(("a", "b", "c", "d")) and len(level) == 3 for level in levels)


def test_title_of_map_asks_campaign_only_in_halo2_builds():
    source = (GAME / "halo2_mode.c").read_text(encoding="utf-8")
    body = source[source.index("int halo2_mode_title_of_map("):]
    body = body[:body.index("\n}\n")]
    # (the multiplayer maps first, as before; the campaign's names after)
    assert body.index("halo2_mode_title_files_multiplayer_map(2") < body.index("h2_campaign_level_index")
    assert "#ifdef HALO_HALO2" in body


def test_join_takes_a_campaign_level_only_in_halo2_mode():
    source = (GAME / "halo2_mode.c").read_text(encoding="utf-8")
    # (a Halo 2 campaign level in Halo 2 mode, or a Halo 3 one in Halo 3 mode: h3_coop.c)
    assert ("boolean campaign = ((game == 2 && map_name && h2_campaign_level_index(map_name) != NONE) ||\n"
            "\t\t\t(game == 3 && h3_coop_campaign_level(map_name))) && halo2_mode_map_installed(map_name);") in source
