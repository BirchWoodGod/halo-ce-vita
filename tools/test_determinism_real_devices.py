"""A determinism run (debug.determinism, port/linux/game/determinism_check.c)
reads no real device: its player is the scripted one (debug.test_input) or
the recording's. A key, the mouse or a controller pressed while the map
loaded was taken into the recording's first tick, and the replays then
showed a second outcome that wasn't the simulation's. A test's virtual
controllers still count. Only an explicit manual campaign recording reads real devices.

Read from port/common/input/host/xinput_sdl.c."""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
INPUT = (ROOT / "port/common/input/host/xinput_sdl.c").read_text(encoding="utf-8")


def body(start):
    at = INPUT.index(start)
    return INPUT[at:INPUT.index("\n}\n", at)]


def test_the_switch_is_the_determinism_setting():
    rule = body("static int real_devices_ignored(void)")
    assert 'config_string("debug.determinism")' in rule
    assert "ignored = setting && setting[0];" in rule
    assert '!strncmp(setting, "record:", 7) && config_boolean("debug.campaign_checkpoint")' in rule


def test_real_controllers_are_left_out_and_virtual_ones_kept():
    listing = body("static int sdl_gamepads(SDL_Gamepad *gamepads[PORT_COUNT])")
    desktop = listing[listing.index("#else"):listing.index("#endif")]
    assert "if (gamepad && !(real_devices_ignored() && !SDL_IsJoystickVirtual(ids[index])))" in desktop


def test_the_keyboard_and_mouse_are_left_out():
    assert "\t\tif (!real_devices_ignored())\n\t\t\tmouse_poll(&input);" in INPUT
    assert "if (!console_is_active() && !chat_typing && !real_devices_ignored())\n\t\t{\n#ifdef HALO_GUIDE" in INPUT


def test_the_scripted_player_still_plays():
    # (debug.test_input's pad is put in after the devices, whatever they were)
    at = INPUT.index("if (!console_is_active() && !chat_typing && !real_devices_ignored())")
    assert INPUT.index("test_input_gamepad(&state->Gamepad);", at) > at
    assert "real_devices_ignored" not in body("static void test_input_gamepad(XINPUT_GAMEPAD *pad)")
