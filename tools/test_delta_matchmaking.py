"""Delta matchmaking for a title's own screens (Halo 2's Quick Match and
OptiMatch, port/linux/game/halo2/h2_match.c; the site's /v1/match,
port/linux/src/browser.c).

- each title has its own playlists: another title's copy names it on the
  playlists' GET and on every POST, and a Halo 1 copy's asks are as they
  were;
- the playlists this copy's Delta services hear are its own title's;
- Halo 2's set of files is the map set it says, so a playlist of the [C]
  servers' files (MCC's) is searched only by copies with them;
- Halo 2's XBOX LIVE Quick Match and OptiMatch open the playlists dialog
  when the site has Halo 2 matchmaking, and do as before when it hasn't;
- a game found is joined through Halo 2's own invite join, with the ticket
  given to Delta Peer as Halo 1's FIND GAME does.

No compiler, no game assets.
"""

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "port" / "linux" / "src"
GAME = ROOT / "port" / "linux" / "game"
HALO2 = GAME / "halo2"


def read(path):
    return path.read_text(encoding="utf-8")


def test_each_title_asks_for_its_own_playlists():
    browser = read(SRC / "browser.c")
    start = browser.index("static void update_match(void)")
    body = browser[start:browser.index("int browser_match_get(", start)]
    # (the GET: ?title= only for a title that says one - Halo 1's is as it was)
    assert '"/v1/match%s%s%s%s", title ? "?title=" : ""' in body
    # (a title's GET says the sets this copy has: the site leaves out what it can't play)
    assert 'title && has[0] ? "&has=" : ""' in body
    assert "delta_title_field(title_current())" in body
    # (every POST: the title appended as the party's asks append it)
    assert "delta_title_append_field(fields, sizeof(fields), title_current())" in body
    # (the site's refusal for another title's playlist, in the player's words)
    assert '"title"' in browser[browser.index("static const char *match_refusal"):start]


def test_the_services_hear_their_own_titles_playlists():
    playlists = read(SRC / "delta_services" / "delta_playlists.c")
    assert "titles_known(title) != delta_title_current()" in playlists
    assert "out->title = titles_known(title);" in playlists


def test_halo2_says_its_files_set_and_joins_its_own_way():
    guide = read(ROOT / "port" / "common" / "ui" / "game" / "guide.c")
    refresh = guide[guide.index("static void match_has_refresh(void)"):]
    refresh = refresh[:refresh.index("\n}\n")]
    assert "browser_files_set(title_current())" in refresh
    # (Halo 2's map packs: a set of their own, after the files' set, when every pack map is here)
    assert refresh.index("browser_files_set(title_current())") < refresh.index("browser_files_map_packs(title_current())")
    assert '",h2packs"' in refresh
    files = read(ROOT / "port" / "linux" / "src" / "halo2_files.c")
    packs = files[files.index("static const char *const halo2_map_pack_maps[]"):]
    assert sorted(re.findall(r'"([a-z_]+)\.map"', packs[:packs.index("};")])) == sorted(
        ["backwash", "containment", "deltatap", "derelict", "dune", "elongation", "gemini", "highplains", "triplicate",
         "turf", "warlock"])
    join = guide[guide.index("static void match_join(void)"):]
    join = join[:join.index("\n}\n")]
    # (the ticket first, then Halo 2's own invite join; Halo 1's as it was)
    assert join.index("delta_peer_game_set_match_ticket(ticket)") < join.index("halo2_mode_join_invite(guide.match.join, 0)")
    assert "#ifdef HALO_HALO2" in join and "browser_screen_join_link(guide.match.join" in join


def test_halo2_and_halo3_say_their_build_stamp():
    # (12-29: a pool server of another build stamp was given a 0.9.3a player's
    # match, and the player left as the game started: the site keeps them apart)
    stamp = read(HALO2 / "h2_net_stamp.c")
    assert "unsigned int h2_net_stamp_build(void)\n{\n\treturn h2_net_stamp_own();" in stamp
    browser = read(SRC / "browser.c")
    start = browser.index("static int match_stamp_append(char *fields, int size)")
    body = browser[start:browser.index("static const char *match_refusal(", start)]
    # (Halo 2 and Halo 3 alone: a Halo 1 copy's asks are as they were)
    assert "if (title_current() == TITLE_HALO1)\n\t\treturn 0;" in body
    assert '", \\"stamp\\": %u", h2_net_stamp_build()' in body
    assert "|| match_stamp_append(fields, sizeof(fields)) < 0)" in browser
    # (the site's refusals for it in the player's words)
    assert 'if (!strcmp(reason, "update"))' in browser and 'if (!strcmp(reason, "updating"))' in browser
    # (a pool server says its own, beside its set of files)
    server = read(ROOT / "port" / "common" / "server" / "host" / "server_matchmaking.c")
    start = server.index("long server_matchmaking_status_json(")
    body = server[start:server.index("if (matchmaking.bots)", start)]
    assert body.index('", \\"files\\": \\"%s\\"", files);') < body.index('", \\"stamp\\": %u", h2_net_stamp_build());')


def test_halo2_menus_use_matchmaking():
    menu = read(HALO2 / "h2_menu.c")
    match = read(HALO2 / "h2_match.c")
    assert "_h2_menu_dialog_match" in menu and "h2_match_fill(shown)" in menu
    assert 'h2_match_open(!strcmp(id, "quickmatch"))' in menu
    # (no playlist to search - the site isn't answering, or none for these
    # files -: Quick Match and OptiMatch open ONLINE GAMES, #4155)
    assert "network_test_request_join_public" not in menu and "h2_menu_online_games_open();" in menu
    # (the two told apart: the site down, or no playlist for these files)
    assert "MATCHMAKING IS DOWN" in match and "NO PLAYLISTS" in match
    assert "_guide_match_no_playlists" in match and "h2_match_line()" in menu
    # (B leaves matchmaking: the leader's search cancelled)
    assert "h2_match_back()" in menu
    for words in ("QUICK MATCH", "OPTIMATCH", "SEARCHING...", "CANCEL SEARCH", "MATCH FOUND", "PARTY LEADER SEARCHES"):
        assert words in match
    # (the one search: the Guide's)
    for call in ("guide_match_search(", "guide_match_cancel(", "guide_match_found("):
        assert call in match
    modules = read(ROOT / "tools" / "modules.txt")
    assert "port/linux/game/halo2/h2_match.c" in modules


def test_matchmaking_text_is_public_safe():
    for path in (HALO2 / "h2_match.c", HALO2 / "h2_match.h"):
        text = read(path)
        for word in ("/Volumes", "NVMe", "puma", "owner", "Claude", "127.0.0.1"):
            assert word not in text, (path.name, word)


def test_halo3_says_it_plays_across_sets():
    # (a Halo 3 copy and a Halo 3 pool server say the cross-set mark beside their files, 0.9.3b on: the site
    # mixes sets only between those that say it, and gives such a match only to a server that says it)
    files = read(ROOT / "port" / "linux" / "src" / "halo2_files.h")
    assert '#define HALO3_FILES_SET_CROSS "h3cross"' in files
    guide = read(ROOT / "port" / "common" / "ui" / "game" / "guide.c")
    refresh = guide[guide.index("static void match_has_refresh(void)"):]
    refresh = refresh[:refresh.index("\n}\n")]
    mark = refresh.index('"," HALO3_FILES_SET_CROSS')
    assert refresh.index("browser_files_set(title_current())") < mark
    assert "title_current() == TITLE_HALO3 && browser_files_set(TITLE_HALO3)" in refresh
    server = read(ROOT / "port" / "common" / "server" / "host" / "server_matchmaking.c")
    status = server[server.index("long server_matchmaking_status_json("):]
    status = status[:status.index("\n}\n")]
    assert 'if (id && !strcmp(id, "halo3"))' in status
    assert '\\"has\\": [\\"%s\\", \\"" HALO3_FILES_SET_CROSS "\\"]' in status
    # (only with its files said: the site falls back to the files when it says none)
    assert status.index('\\"files\\": \\"%s\\"') < status.index("HALO3_FILES_SET_CROSS")


def test_the_first_listing_names_this_copys_sets():
    # (#4555: a Halo 2 or Halo 3 copy's first GET waited for nothing and said
    # the Xbox's set whatever its files were; it now waits for its files to
    # be known and names their sets, and asks again at once when they change)
    browser = read(SRC / "browser.c")
    start = browser.index("static void update_match(void)")
    body = browser[start:browser.index("int browser_match_get(", start)]
    assert "browser_files_match_sets(title_current(), sets, sizeof(sets))" in body
    assert "(!titled || matchmaking.has_set || sets_known)" in body
    assert "strcmp(has, matchmaking.listed_has)" in body
    assert 'snprintf(matchmaking.listed_has, sizeof(matchmaking.listed_has), "%s", has);' in body
    # (a matchmaking screen opened with no playlist to play: asked at once)
    guide = read(ROOT / "port" / "common" / "ui" / "game" / "guide.c")
    refresh = guide[guide.index("void guide_match_refresh(void)"):]
    refresh = refresh[:refresh.index("\n}\n")]
    assert "guide.match.playlist_count <= 0" in refresh and "browser_match_list_now();" in refresh
