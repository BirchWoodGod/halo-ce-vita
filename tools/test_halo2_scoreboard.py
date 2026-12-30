"""Halo 2 mode's scoreboard (port/linux/game/halo2/h2_hud.c, h2_hud_draw_scores)
as Halo 2 draws it: its cells, its colours, when it opens and the HUD it
hides. These read the source."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HUD = ROOT / "port" / "linux" / "game" / "halo2" / "h2_hud.c"
ENGINE = ROOT / "source" / "game" / "game_engine.c"


def read(path):
    return path.read_text(encoding="latin-1")


def function(text, signature):
    body = text[text.rindex(signature):]
    return body[:body.index("\n}\n")]


def test_the_cells_are_halo_2s():
    text = read(HUD)
    for name, value in (("ROW", 20), ("PLACE", 25), ("ICON", 20), ("SCORE", 54), ("XBOX_WIDTH", 261), ("XBOX_LEFT", 134)):
        assert re.search(r"H2_SCORES_%s = %d," % (name, value), text), name


def test_rows_are_their_owners_colour():
    draw = function(read(HUD), "int h2_hud_draw_scores(")
    # (the background a quarter opacity, the text lightened, a dimmed row's darker)
    assert draw.count("a * 0.25f") >= 6
    assert "rgb[c] * 0.3f + 0.7f" in draw and "0.4f : 1.0f" in draw
    # (a player row's score is his own, not his team's)
    assert "get_player_score(iterator.datum_index, _get_score_individual)" in draw


def test_the_players_own_row_pulses():
    draw = function(read(HUD), "int h2_hud_draw_scores(")
    assert "rows[i].player == player_index" in draw and "sin(" in draw


def test_it_opens_before_a_respawn_and_hides_the_hud():
    text = read(HUD)
    rule = function(text, "int h2_hud_scores_open(")
    assert "respawn_timer / TICKS_PER_SECOND <= 1" in rule and "3 * TICKS_PER_SECOND" in rule
    draw = function(text, "int h2_hud_draw(")
    assert "game_engine_scores_open_fraction(local_player_index) >= 1.0f" in draw


def test_halo_1_is_unchanged_without_the_mode():
    engine = read(ENGINE)
    post = function(engine, "static void game_engine_post_rasterize_in_game(")
    assert "HALO2(&& !h2_hud_scores_open(player_index))" in post
    assert post.count("HALO2(* h2_hud_scores_rate())") == 2
    assert "HALO2(int h2_hud_scores_open(long player_index);" in engine


def test_a_dead_players_line_is_at_the_bottom():
    text = read(HUD)
    status = function(text, "int h2_hud_draw_status(")
    assert "H2_HUD_JUSTIFY_CENTER" in status and "- 22" in status
    assert "game_engine_scores_open_fraction(local_player_index) >= 1.0f" in status
    hud = read(ROOT / "source" / "interface" / "hud.c")
    assert "HALO2(if (h2_rules_level() && player->unit_index == NONE) { hud_enable_custom_state_message(render.local_player_index, FALSE); return; })" in hud
    engine = read(ENGINE)
    assert "h2_hud_draw_status((short)local_player_index, player_index);" in engine


def test_waypoints_and_lines_wait_for_the_scoreboard():
    text = read(HUD)
    arrows = function(text, "int h2_hud_nav_point_draw(")
    assert "game_engine_scores_open_fraction(local_player_index) >= 1.0f" in arrows
    style = function(text, "boolean h2_hud_messages_style(")
    assert "game_engine_scores_open_fraction(local_player_index) >= 1.0f ? 0.0f : 1.0f" in style
