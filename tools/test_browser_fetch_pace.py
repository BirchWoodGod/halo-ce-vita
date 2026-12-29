"""ONLINE GAMES fetched, filtered and sorted the whole game list every frame:
up to BROWSER_MAXIMUM_GAMES records copied, an insertion sort that moved
whole records, and a settings lookup (display.opence_empty_servers) in
every compare. The screen now fetches a few times a second (and at once on
anything the player does that changes the list), reads the setting once a
fetch, and sorts the records' indexes.

Read from port/linux/game/browser_screen.c."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCREEN = (ROOT / "port/linux/game/browser_screen.c").read_text(encoding="utf-8")


def body(start):
    at = SCREEN.index(start)
    return SCREEN[at:SCREEN.index("\n}\n", at)]


def test_the_screen_fetches_on_a_pace_not_every_frame():
    process = body("void browser_screen_process(\n\tvoid)\n{")
    head = process[:process.index("if (browser_screen.join_preview)")]
    assert re.search(r"if \(!browser_screen\.fetch_time \|\| system_milliseconds\(\) - browser_screen\.fetch_time >= "
                     r"BROWSER_SCREEN_FETCH_MILLISECONDS\)\n\t\tfetch_games\(\);", head)
    assert "BROWSER_SCREEN_FETCH_MILLISECONDS = 250," in SCREEN


def test_a_fetch_reads_the_fold_setting_once():
    fetch = body("static void fetch_games(\n\tvoid)\n{")
    assert fetch.count("view_folds()") == 1
    assert "browser_screen.folds = fold;" in fetch
    assert "browser_screen.fetch_time = system_milliseconds();" in fetch
    folded = body("static boolean folded_game(")
    assert "browser_screen.folds" in folded and "view_folds()" not in folded


def test_the_sort_moves_indexes_not_records():
    fetch = body("static void fetch_games(\n\tvoid)\n{")
    sort = fetch[fetch.index("/* (insertion, of their indexes"):fetch.index("browser_screen.listed = browser_screen.count;")]
    assert "compare_games(&browser_screen.games[order[other - 1]]," in sort
    assert "order[other] = order[other - 1];" in sort
    # (the records are copied once, in the sorted order)
    assert "sorted[index] = browser_screen.games[order[index]];" in sort
    assert "struct browser_game game =" not in sort


def test_what_the_player_changes_still_fetches_at_once():
    for change in ("browser_list_filter_cycle();\n\t\tfetch_games();",
                   "browser_screen.sort = (short)((browser_screen.sort + 1) % NUMBER_OF_SORTS);\n\t\tfetch_games();"):
        assert change in SCREEN, change
    assert "fetch_games();" in body("static void show_view(")
    assert "fetch_games();" in body("static void toggle_fold(\n\tvoid)\n{")
