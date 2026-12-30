#!/usr/bin/env python3
"""Map sharing on by default, asked once: network.map_share's default is
true; a game hosted from the menus shares only once its player was asked
(network.map_share_asked) or chose the setting in config.toml; a dedicated
server shares without asking; "Don't share" turns the setting off; the
question is short and names where to turn it off. Reads the source.

    python3 -m pytest -q tools/test_map_share_default.py
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CONFIG = (ROOT / "port" / "linux" / "src" / "port_config.c").read_text()
ROWS = (ROOT / "port" / "linux" / "src" / "settings_rows.c").read_text()
HOST = (ROOT / "port" / "linux" / "game" / "map_share_host.c").read_text()
PLATFORM = (ROOT / "port" / "linux" / "src" / "sdl_platform.c").read_text()


def setting(name):
    m = re.search(r'\{ "%s", (_config_\w+), "([^"]*)"' % re.escape(name), CONFIG)
    assert m, name
    return m.group(1), m.group(2)


def function(text, name):
    m = re.search(r"\n[^\n]*\b%s\(\s*(void)?\)\s*\{(.*?)\n\}" % re.escape(name), text, re.S)
    assert m, name
    return m.group(2)


def test_defaults():
    assert setting("network.map_share") == ("_config_boolean", "true")
    assert setting("network.map_share_asked") == ("_config_boolean", "false")


def test_asked_is_the_games_own_record():
    assert '{ "network.map_share_asked", "the game\'s own record" }' in ROWS


def test_listen_host_waits_for_the_answer():
    answered = function(HOST, "host_sharing_answered")
    assert "browser_dedicated()" in answered
    assert 'config_chosen("network.map_share")' in answered
    assert 'config_boolean("network.map_share_asked")' in answered
    sharing = function(HOST, "host_sharing")
    assert 'config_boolean("network.map_share")' in sharing and "host_sharing_answered()" in sharing


def test_answers_are_kept():
    ask = function(HOST, "host_sharing_ask")
    assert 'config_write_boolean("network.map_share", 0)' in ask
    assert 'config_write_boolean("network.map_share_asked", 1)' in ask
    # (a run that cannot ask writes nothing and shares nothing)
    assert re.search(r"if \(answer < 0\)\s*\{[^}]*return;", ask)
    # (asked before the port opens, only on a Custom Edition map)
    assert re.search(r"if \(!host_sharing\(\) && host_current_map\([^)]*\) && map_share_level_file\([^)]*\)\)\s*host_sharing_ask\(\);",
                     HOST)


def test_question_text():
    ask = function(PLATFORM, "platform_map_share_ask")
    assert '"Share maps"' in ask and '"Don\'t share"' in ask
    assert "This shares maps you have with players who need them." in ask
    assert "You can turn it off in Settings" in ask
    assert "platform_run_is_quiet()" in ask
    # (asked just after the player starts a game: Return answers nothing)
    assert '{ 0, 1, "Share maps" }' in ask
    assert '{ SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Don\'t share" }' in ask


def test_no_press_of_before_answers():
    ask = function(PLATFORM, "platform_map_share_ask")
    # (the press that started the game let go first, the game's events cleared)
    assert "map_share_input_held()" in ask and "SDL_FlushEvents" in ask
    held = function(PLATFORM, "map_share_input_held")
    assert "SDL_GetKeyboardState" in held and "SDL_GetMouseState" in held and "SDL_GetGamepadButton" in held
    # (an answer too soon, or from a key held down, is not taken: asked again)
    assert "#define MAP_SHARE_GUARD 0.5" in PLATFORM
    assert re.search(r"map_share_now\(\) - shown < MAP_SHARE_GUARD \|\| \(pressed > 0\.0 && pressed < shown \+ MAP_SHARE_GUARD\) \|\| repeat\)", ask)
    assert "continue;" in ask
    # (the game's hold on the mouse - its cursor over the box - let go while it is up)
    assert ask.index("platform_mouse_capture(FALSE)") < ask.index("SDL_ShowMessageBox") < ask.index("platform_mouse_capture(TRUE)")
    # (every answer logged with its press and where it came from)
    assert 'platform_log("map share: answered' in ask and "map_share_answer_press(" in ask
