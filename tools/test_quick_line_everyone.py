"""A controller's quick line to everyone in a team game (#1339): with
chat.quick_all_button set, holding that button as D-pad down sends the line
sends it to everyone; off (the default), a team game's line goes to the
team, as before (port/linux/game/chat.c)."""

from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CHAT = (ROOT / "port" / "linux" / "game" / "chat.c").read_text(encoding="utf-8")
CONFIG = (ROOT / "port" / "linux" / "src" / "port_config.c").read_text(encoding="utf-8")


def body(name):
    start = CHAT.index(name)
    start = CHAT.index("\n{", start)
    return CHAT[start:CHAT.index("\n}\n", start)]


def test_the_setting_is_off_by_default_everywhere():
    entry = CONFIG[CONFIG.index('{ "chat.quick_all_button"'):]
    entry = entry[:entry.index("},")]
    assert '"\\"off\\""' in entry and "_platform_all | _platform_xbox" in entry


def test_each_name_is_a_button_and_anything_else_none():
    names = body("static short quick_all_button(void)")
    for name, button in (("back", "_gamepad_binary_button_back"), ("white", "_gamepad_analog_button_white"),
                         ("black", "_gamepad_analog_button_black")):
        assert f'if (!strcmp(name, "{name}"))\n\t\treturn {button};' in names
    assert names.rstrip().endswith("return NONE;")


def test_a_team_game_goes_to_everyone_only_with_the_button_held():
    scope = body("static short quick_scope(")
    assert scope.index("if (!teams)") < scope.index("return _delta_chat_scope_all;")
    held = scope.index("all_button != NONE && pad && pad->buttons[all_button]")
    assert held < scope.rindex("return _delta_chat_scope_team;")


def test_the_quick_line_is_sent_by_that_scope_and_the_hint_says_so():
    buttons = body("static void quick_buttons(void)")
    assert "short scope = quick_scope(game_teams(chat_game()), quick_all_button(), pad);" in buttons
    assert "game_teams(chat_game()) ? _delta_chat_scope_team" not in buttons
    assert CHAT.count("quick_hint());") == 2
    assert '"D-pad down: send"' in body("static char const *quick_hint(void)")
