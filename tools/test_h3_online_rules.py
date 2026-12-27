"""Halo 3's presence and search screen tips (port/linux/game/halo2/h3_online_rules.h):
what a player is doing, from where the front end is and what the game plays,
and which tip shows. The header is compiled with the system's C compiler and
its rules run."""
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
HALO2 = ROOT / "port" / "linux" / "game" / "halo2"

PROGRAM = r"""
#include <stdio.h>
#include "h3_online_rules.h"

/* (delta_presence.c's, as it names them) */
const char *delta_presence_activity_key(int activity)
{
	static const char *const keys[] = { "", "menus", "campaign", "multiplayer", "splitscreen", "custom", "matchmaking", "forge",
		"theater" };

	return activity > 0 && activity < NUMBER_OF_DELTA_ACTIVITIES ? keys[activity] : "";
}

#define CHECK(x) do { if (!(x)) { printf("FAILED %s (line %d)\n", #x, __LINE__); failed++; } } while (0)

static struct h3_online_presence made(struct h3_online_inputs in)
{
	struct h3_online_presence out;

	h3_online_presence_make(&in, &out);
	return out;
}

int main(void)
{
	int failed = 0;
	struct h3_online_inputs in;
	struct h3_online_presence p;
	char line[160];
	unsigned long long t;
	unsigned last = 99;

	/* the front end */
	memset(&in, 0, sizeof(in));
	in.where = _h3_online_where_main;
	p = made(in);
	CHECK(p.activity == DELTA_ACTIVITY_MENUS && p.stage == _h3_online_stage_none && p.difficulty == -1);
	in.where = _h3_online_where_none;
	CHECK(made(in).activity == DELTA_ACTIVITY_MENUS);
	in.where = _h3_online_where_campaign_lobby;
	p = made(in);
	CHECK(p.activity == DELTA_ACTIVITY_CAMPAIGN && p.stage == _h3_online_stage_lobby);
	in.where = _h3_online_where_matchmaking_lobby;
	CHECK(made(in).activity == DELTA_ACTIVITY_MATCHMAKING && made(in).stage == _h3_online_stage_lobby);
	in.where = _h3_online_where_searching;
	CHECK(made(in).activity == DELTA_ACTIVITY_MATCHMAKING && made(in).stage == _h3_online_stage_searching);
	in.where = _h3_online_where_custom_lobby;
	CHECK(made(in).activity == DELTA_ACTIVITY_CUSTOM && made(in).lobby == DELTA_LOBBY_NONE);
	in.listed = 1;
	CHECK(made(in).lobby == DELTA_LOBBY_OPEN);
	in.listed = 0;
	in.where = _h3_online_where_forge_lobby;
	CHECK(made(in).activity == DELTA_ACTIVITY_FORGE && made(in).lobby == DELTA_LOBBY_NONE);
	in.where = _h3_online_where_theater_lobby;
	CHECK(made(in).activity == DELTA_ACTIVITY_THEATER);

	/* a campaign, alone and co-op, at its difficulty */
	memset(&in, 0, sizeof(in));
	in.in_game = in.campaign = 1;
	in.difficulty = 3;
	in.players = 1;
	in.map = "010_jungle";
	p = made(in);
	CHECK(p.activity == DELTA_ACTIVITY_CAMPAIGN && p.stage == _h3_online_stage_playing && p.difficulty == 3 && !p.coop);
	CHECK(!p.map[0] && !p.game_type[0]);
	in.players = 2;
	CHECK(made(in).coop);
	in.difficulty = 7;
	CHECK(made(in).difficulty == -1);
	in.difficulty = 3;
	p = made(in);
	h3_online_presence_said(&p, line, (int)sizeof(line));
	CHECK(!strcmp(line, "campaign, playing, legendary, co-op"));

	/* a custom game: its game type; hosted for the game list, open */
	memset(&in, 0, sizeof(in));
	in.in_game = 1;
	in.game_type = "slayer";
	in.map = "guardian";
	p = made(in);
	CHECK(p.activity == DELTA_ACTIVITY_CUSTOM && !strcmp(p.game_type, "slayer") && !p.map[0] && p.lobby == DELTA_LOBBY_NONE);
	in.listed = 1;
	CHECK(made(in).lobby == DELTA_LOBBY_OPEN);
	p = made(in);
	h3_online_presence_said(&p, line, (int)sizeof(line));
	CHECK(!strcmp(line, "custom, playing, slayer"));
	/* split screen, matchmaking (no game type: the playlist's) */
	in.listed = 0;
	in.split_screen = 1;
	CHECK(made(in).activity == DELTA_ACTIVITY_SPLITSCREEN && !strcmp(made(in).game_type, "slayer"));
	in.matchmade = 1;
	CHECK(made(in).activity == DELTA_ACTIVITY_MATCHMAKING && !made(in).game_type[0]);
	/* Forge: its map */
	memset(&in, 0, sizeof(in));
	in.in_game = in.forge = 1;
	in.game_type = "slayer";
	in.map = "Shrine";
	p = made(in);
	CHECK(p.activity == DELTA_ACTIVITY_FORGE && !strcmp(p.map, "shrine") && !p.game_type[0]);
	{
		struct delta_presence_detail detail;

		h3_online_presence_detail(&p, &detail);
		CHECK(!strcmp(detail.stage, "playing") && !detail.difficulty && !strcmp(detail.map, "shrine") && !detail.game_type[0]);
	}
	/* keys only: anything else is no key */
	in.map = "Last Resort";
	CHECK(!made(in).map[0]);
	in.map = "a_very_long_map_name_past_the_keys_room";
	CHECK(!made(in).map[0]);
	in.map = NULL;
	CHECK(!made(in).map[0]);

	/* the tips: one of 32, never the same twice running, the same for every machine in the same slot */
	for (t = 1767000000ull; t < 1767000000ull + 15ull * 2000ull; t += 15)
	{
		unsigned pick = h3_online_tip_pick(t, 15);

		CHECK(pick < H3_ONLINE_TIP_PICKS);
		CHECK(pick != last);
		CHECK(h3_online_tip_pick(t + 14, 15) == pick);
		last = pick;
	}
	CHECK(h3_online_tip_pick(1767000000ull, 0) == h3_online_tip_pick(1767000000ull, H3_ONLINE_TIP_CYCLE_SECONDS));
	printf("%s\n", failed ? "FAILED" : "ok");
	return failed != 0;
}
"""


@pytest.mark.skipif(not shutil.which("cc"), reason="no C compiler")
def test_h3_online_rules(tmp_path):
    source = tmp_path / "rules.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "rules"
    subprocess.run(["cc", "-std=c99", "-Wall", "-Werror", "-I", str(HALO2), str(source), "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip() == "ok"
