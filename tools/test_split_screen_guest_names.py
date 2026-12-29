"""A split screen guest (a player who joins on another local player's Halo
profile: the lobby's local_join gives player 1's when no profile of its own
is free) is named after that player, as Xbox Live's guests were:
"Name [1]", "Name [2]". The name is cut to make room in the game's
11 letters.

The rule is compiled from network_rules.c; the client's add-player request
is read for where it asks the rule."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
CLIENT = (ROOT / "source/networking/network_client_manager.c").read_text(encoding="utf-8")

RULES = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port/linux/game/network_rules.h"
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static void wide(uint16_t *out, const char *text) { do *out++ = (uint16_t)(unsigned char)*text; while (*text++); }
static int same(const uint16_t *name, const char *text)
{
	while (*text) if (*name++ != (uint16_t)(unsigned char)*text++) return 0;
	return *name == 0;
}
int main(void)
{
	uint16_t name[16];

	wide(name, "Milenko");
	network_rules_guest_name(name, 12, 1);
	CHECK(same(name, "Milenko [1]"));
	/* (cut to make room in 11 letters; no space left before the mark) */
	wide(name, "Chief 117");
	network_rules_guest_name(name, 12, 2);
	CHECK(same(name, "Chief 1 [2]"));
	wide(name, "Master Chief");
	network_rules_guest_name(name, 12, 3);
	CHECK(same(name, "Master [3]"));
	/* (a guest outside 1 to 9: unchanged) */
	wide(name, "Milenko");
	network_rules_guest_name(name, 12, 0);
	CHECK(same(name, "Milenko"));
	network_rules_guest_name(name, 12, 10);
	CHECK(same(name, "Milenko"));
	/* (no room: unchanged) */
	network_rules_guest_name(name, 4, 1);
	CHECK(same(name, "Milenko"));
	return 0;
}
"""


def test_the_rule(tmp_path):
    compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        pytest.skip("no C compiler")
    source = tmp_path / "guest.c"
    source.write_text(RULES)
    binary = tmp_path / "guest"
    subprocess.run([compiler, "-std=c11", "-Wall", "-Werror", "-I", str(ROOT), str(source),
                    str(ROOT / "port/linux/game/network_rules.c"), "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


def test_the_client_names_a_guest_before_it_asks_the_host():
    start = CLIENT.index("player_ui_get_active_player_profile(local_player_index, &profile);")
    request = CLIENT[start:CLIENT.index("switch (client->state)", start)]
    guest = request[request.index("long profile_index = player_ui_get_active_player_profile_index(local_player_index);"):]
    # (counted among this machine's players before it, on the same profile)
    assert "other < local_player_index" in guest
    assert "player_ui_local_player_wants_to_play_multiplayer(other)" in guest
    assert "player_ui_get_active_player_profile_index(other) == profile_index" in guest
    assert "network_rules_guest_name((uint16_t *)player.name, NETWORK_PLAYER_NAME_LENGTH, guest);" in guest
    # (after the Delta handle takes the name, so a guest of a linked profile is "Handle [1]")
    assert request.index("profile_names_local_game_name(") < request.index("network_rules_guest_name(")
