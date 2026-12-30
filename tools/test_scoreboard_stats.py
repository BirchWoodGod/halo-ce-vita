"""The scoreboard's kills and deaths (game_engine.c's scoreboard_stats_shown):
a multiplayer game outside Xbox content has Kills, Assists and Deaths after
the score, as Halo PC's and Custom Edition's Tab scoreboard has them (Place,
Name, Score, Kills, Assists, Deaths, Ping); Xbox content keeps the Xbox's
score and ping. Network co-op's list has kills and deaths with
display.coop_scoreboard_stats (off by default): the host counts the enemies
each player killed and keeps the counts across a revert. Nothing new is
sent. Based on OpenCE #956 and #966 by Guven and chester."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


ENGINE = read("source/game/game_engine.c")


def test_shown_outside_xbox_content_and_in_coop_by_its_setting():
    shown = function(ENGINE, "scoreboard_stats_shown")
    assert 'return config_boolean("display.coop_scoreboard_stats") != 0;' in shown
    assert "return !map_kind_is(MAP_KIND_XBOX);" in shown
    config = read("port/linux/src/port_config.c")
    assert re.search(r'\{ "display\.coop_scoreboard_stats", _config_boolean, "false"', config)


def test_the_columns_are_halo_pcs():
    board = function(ENGINE, "game_engine_rasterize_scoreboard")
    # (the carnage report's headings: kills 0x45, assists 0x46, deaths 0x47)
    for index in ("0x45", "0x46", "0x47"):
        assert "unicode_string_list_get_string(string_list_index, %s)" % index in board
    # (in that order, after the score and before the ping)
    assert 'L"%s\\t%s\\t%s\\t", kills_name, assists_name, deaths_name' in board
    assert 'L"%s\\t%s\\t%s\\t", kills, assists, deaths' in board
    assert "player->statistics.kills[0]" in board and "player->statistics.assists[0]" in board
    assert "player->statistics.deaths" in board
    # (co-op has no assists' column; no columns where one doesn't fit)
    assert "scoreboard_assists_width = campaign ? 0 : SCOREBOARD_ASSISTS_WIDTH;" in board
    assert "if (width < SCOREBOARD_COLUMN_WIDTH)" in board
    row = function(ENGINE, "scoreboard_draw_row")
    assert "tab_stops[7]" in row and "if (scoreboard_kills_width)" in row


def test_coop_counts_enemies_and_keeps_them_across_a_revert():
    coop = read("port/linux/game/network_coop.c")
    record = function(coop, "network_coop_record_kill")
    assert "if (killing_player_index == NONE || !coop_host())" in record
    assert "dead_unit->unit.actor_index == NONE && dead_unit->unit.swarm_actor_index == NONE" in record
    assert "game_team_is_enemy(" in record and "statistics.kills[0] < SHORT_MAX" in record
    statistics = read("source/game/game_statistics.c")
    assert "network_coop_record_kill(dead_unit_index, killing_player_index);" in statistics
    main = read("source/main/main.c")
    revert = function(main, "main_coop_host_revert")
    assert revert.index("network_coop_reverting();") < revert.index("game_state_revert();")
    assert "coop_restore_counts();" in function(coop, "network_coop_reverted")
    restore = function(coop, "coop_restore_counts")
    # (a player the checkpoint never spawned keeps no deaths: players.c's first spawn)
    assert "if (player->unit_index != NONE || player->statistics.deaths != 0)" in restore


def test_settings_rows():
    rows = read("port/linux/src/settings_rows.c")
    assert '"CO-OP KILLS AND DEATHS", "display.coop_scoreboard_stats", _kind_toggle' in rows
    assert '"display.coop_scoreboard_stats"' in read("port/common/ui/game/menu_screens.c")
