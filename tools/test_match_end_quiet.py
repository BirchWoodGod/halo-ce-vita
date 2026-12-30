"""A match's server closes its game after the carnage report: the client in
that game's postgame says nothing ("The System Link game has closed down" is
for other games), in every title that plays Delta's matches."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def function(text, head):
    start = text.rindex(head)
    return text[start:text.index("\n}\n", start)]


def test_postgame_close_quiet_for_a_match():
    text = (ROOT / "source/networking/network_client_manager.c").read_text(encoding="utf-8")
    postgame = function(text, "static boolean network_game_client_idle_postgame(")
    quiet = postgame.index("guide_match_in_game()")
    assert quiet < postgame.index("display_error_when_main_menu_loaded(4)")
    assert "#ifdef HALO_GUIDE" in postgame[:quiet]
    # (the in-game path keeps its error: a match's game closing mid-game is news)
    ingame = function(text, "static boolean network_game_client_idle_ingame(")
    assert "guide_match_in_game" not in ingame


def test_in_game_is_the_joined_match():
    guide = (ROOT / "port/common/ui/game/guide.c").read_text(encoding="utf-8")
    assert "return guide.match_joined;" in function(guide, "boolean guide_match_in_game(void)")
    assert "boolean guide_match_in_game(void);" in (ROOT / "port/linux/game/guide.h").read_text(encoding="utf-8")


def test_main_loop_says_no_error_for_it():
    main = (ROOT / "source/main/main.c").read_text(encoding="utf-8")
    at = main.index("if (network_game_client_match_end_take())")
    assert at < main.index("display_error_when_main_menu_loaded(6);", at)
    client = (ROOT / "source/networking/network_client_manager.c").read_text(encoding="utf-8")
    assert "network_game_client_match_ended = TRUE;" in function(client, "static boolean network_game_client_idle_postgame(")
