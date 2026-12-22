"""tools/h2_loopback_match.py: --time-limit reaches a playlist's games.

The limit is written as game type files the server's playlist has to name.
With --playlist the entries kept their own game types, so none of the
playlist's games had the limit.
"""
import h2_loopback_match


def test_time_limit_names_a_timed_copy_of_each_playlist_game_type():
    entries, timed = h2_loopback_match.timed_entries(
        "guardian slayer\nconstruct slayer\n# a comment\n\nisolation team_slayer\n", {"timed": "slayer"})
    assert entries == "guardian timed_slayer\nconstruct timed_slayer\n# a comment\n\nisolation timed_team_slayer\n"
    assert timed == {"timed": "slayer", "timed_slayer": "slayer", "timed_team_slayer": "team_slayer"}


def test_an_entry_that_names_the_timed_game_type_is_kept():
    entries, timed = h2_loopback_match.timed_entries("guardian timed\n", {"timed": "slayer"})
    assert entries == "guardian timed\n"
    assert timed == {"timed": "slayer"}
