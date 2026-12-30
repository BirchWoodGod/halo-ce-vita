"""A team game's lobby waits for a player on each team (network_rules.c,
network_rules_lobby_needs_both_teams; network_server_manager.c's
server_needs_more_teams asks it).

A game you host may start with only you (game.start_with_one_player, on by
default off the dedicated server). That used to skip the team check
altogether, so a team game with two players or more on one team could
start, and a team game with one team left ends at once: the cross-play
gate's SWAT and Hardcore games on our host ended at their first tick when an
OpenCE client's player was still on the host's team as the start came.

Needs a C compiler; no game assets.
"""

import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent

PROGRAM = r"""
#include "port/linux/include/halo_port_limits.h"
#include "port/linux/game/network_rules.h"

#include <stdio.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

int main(void)
{
	CHECK(!network_rules_lobby_needs_both_teams(0, 0, 4), "a game without teams never waits for them");
	CHECK(!network_rules_lobby_needs_both_teams(0, 1, 4), "nor one that may start alone");
	CHECK(network_rules_lobby_needs_both_teams(1, 0, 0) && network_rules_lobby_needs_both_teams(1, 0, 1) &&
		network_rules_lobby_needs_both_teams(1, 0, 2), "a team game that can't start alone: always, as the Xbox's");
	CHECK(!network_rules_lobby_needs_both_teams(1, 1, 0) && !network_rules_lobby_needs_both_teams(1, 1, 1),
		"one that may start alone: not with one player (or none yet)");
	CHECK(network_rules_lobby_needs_both_teams(1, 1, 2) && network_rules_lobby_needs_both_teams(1, 1, 16),
		"but with two players or more, as any team game");
	return failures ? 1 : 0;
}
"""


def compiler():
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    return cc


def test_lobby_needs_both_teams(tmp_path):
    source = tmp_path / "lobby_teams.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "lobby_teams"
    subprocess.run([compiler(), "-std=c11", "-Wall", "-I", str(ROOT), "-I", str(ROOT / "port/linux/game"), str(source),
                    str(ROOT / "port/linux/game/network_rules.c"), str(ROOT / "source/networking/opence_wire.c"),
                    "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout


def test_the_host_asks_it():
    """server_needs_more_teams counts the teams whenever the rule says so,
    with the game's own players: no longer skipped for a game that may
    start alone"""
    source = (ROOT / "source/networking/network_server_manager.c").read_text(encoding="utf-8")
    start = source.index("boolean server_needs_more_teams(\n")
    body = source[start:source.index("\n}\n", start)]
    assert re.search(r"network_rules_lobby_needs_both_teams\(server->game\.variant\.universal_variant\.teams != 0,\s*"
                     r"network_game_solo_game\(\), \(long\)server->game\.player_count\)", body)
    assert "&& !network_game_solo_game()" not in body
    # (and the countdown asks that)
    assert "boolean teams_full = !server_needs_more_teams(server);" in source


def test_matchmaking_teams_are_the_tickets():
    """A matchmaking server's players stay on their tickets' teams: the
    game type's auto team balance, which moves the bigger team's last
    player, is not run there (a party of 3 against 1 before the bots are in
    would lose a member to the other team). The tickets' teams go on first,
    then the balance, which a matchmaking server skips."""
    source = (ROOT / "source/networking/network_server_manager.c").read_text(encoding="utf-8")
    start = source.index("static boolean network_game_server_idle_pregame_tasks(")
    body = source[start:source.index("send the lobby changes collected", start)]
    assert body.index("server_matchmaking_pregame(&server->game)") < body.index("auto_team_balance")
    assert re.search(r"variant_options\.auto_team_balance\s*#ifdef HALO_GAME_BROWSER\s*&& !server_matchmaking_active\(\)",
                     body)
