"""Halo 2 and Halo 3 modes' own keyboard tables, config.toml's
[controls_halo2] and [controls_halo3] (port/linux/src/port_config.c,
xinput_sdl.c): a key table for each game that falls back to [controls], so
Halo's own keys and their defaults are as they were.

Builds port_config.c on its own, as tools/test_port_config.py does, with and
without the mode. Needs only a C compiler."""
import os
import re
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_port_config as port_config

ROOT = Path(__file__).resolve().parent.parent
XINPUT = ROOT / "port" / "common" / "input" / "host" / "xinput_sdl.c"
CONFIG = ROOT / "port" / "linux" / "src" / "port_config.c"

CC = os.environ.get("CC", "cc")
port_config.DEFINES["desktop_halo2"] = port_config.DEFINES["desktop"] + ["-DHALO_HALO2"]


def actions():
    """[controls]' actions, as xinput_sdl.c's binding_settings names them"""
    text = XINPUT.read_text(encoding="latin-1")
    table = text.split("binding_settings[NUMBER_OF_HALO_KEYBOARD_ACTIONS] =", 1)[1].split("};", 1)[0]
    names = re.findall(r'"controls\.(\w+)"', table)
    assert len(names) >= 24
    return names


@pytest.fixture(scope="module")
def programs(tmp_path_factory):
    folder = tmp_path_factory.mktemp("key_tables")
    return {kind: port_config.build(CC, kind, folder / kind) for kind in ("desktop", "desktop_halo2")}


def case(programs, kind, tmp_path, name):
    return port_config.Case(programs[kind], tmp_path / name)


def get(case, *names):
    """settings' values (Case.get's names have no digit in the section's)"""
    return dict(re.findall(r"^([a-z_0-9]+\.[a-z_0-9]+)=(.*)$", case.run("get", *names)[1], re.M))


def controls_section(text):
    """the file's [controls] section, header to the next section"""
    return re.search(r"^\[controls\]\n.*?(?=^\[)", text, re.M | re.S).group(0)


def test_every_action_has_a_key_in_each_games_table(programs, tmp_path):
    mode = case(programs, "desktop_halo2", tmp_path, "mode")
    names = actions()
    values = get(mode, *[f"controls_halo{game}.{name}" for game in (2, 3) for name in names])
    assert len(values) == 2 * len(names)
    # (empty: each follows [controls])
    assert set(values.values()) == {""}
    assert mode.run("duplicates")[1].strip() == "duplicates=none"


def test_halos_own_table_is_as_it_was(programs, tmp_path):
    """the mode's build writes the same [controls], byte for byte, and no
    table of Halo 2's or Halo 3's; the defaults are the same"""
    plain = case(programs, "desktop", tmp_path, "plain")
    mode = case(programs, "desktop_halo2", tmp_path, "mode")
    names = [f"controls.{name}" for name in actions()]
    assert plain.get(*names)[0] == mode.get(*names)[0]
    assert controls_section(plain.text()) == controls_section(mode.text())
    assert "controls_halo" not in mode.text()


def test_a_games_key_round_trips_and_leaves_controls_alone(programs, tmp_path):
    mode = case(programs, "desktop_halo2", tmp_path, "mode")
    names = [f"controls.{name}" for name in actions()]
    before, _ = mode.get(*names)
    section = controls_section(mode.text())
    mode.run("write", "controls_halo2.jump", "Left Alt, Mouse 5")
    mode.run("write", "controls_halo3.zoom", "None")
    values = get(mode, "controls_halo2.jump", "controls_halo3.zoom", "controls_halo3.jump", "controls_halo2.zoom")
    assert values == {"controls_halo2.jump": "Left Alt, Mouse 5", "controls_halo3.zoom": "None",
        "controls_halo3.jump": "", "controls_halo2.zoom": ""}
    # ([controls] untouched: its values and its lines)
    assert mode.get(*names)[0] == before
    assert controls_section(mode.text()) == section
    assert re.search(r'^\[controls_halo2\]\n(?:.*\n)*?jump = "Left Alt, Mouse 5"$', mode.text(), re.M)
    # (back to empty: [controls]' again)
    mode.run("reset", "controls_halo2.jump")
    assert get(mode, "controls_halo2.jump") == {"controls_halo2.jump": ""}
    assert mode.get(*names)[0] == before


def test_a_games_table_falls_back_to_controls(programs, tmp_path):
    mode = case(programs, "desktop_halo2", tmp_path, "mode")
    mode.run("write", "controls_halo2.jump", "Left Alt")
    mode.run("write", "controls.reload", "P")

    def binding(game, *names):
        found = re.findall(r"^binding (\S+)=(\S+) \"(.*)\"$", mode.run("binding", str(game), *names)[1], re.M)
        return {name: (setting, keys) for name, setting, keys in found}

    # (Halo: [controls], whatever the other tables say)
    assert binding(0, "controls.jump", "controls.reload") == {
        "controls.jump": ("controls.jump", "Space"), "controls.reload": ("controls.reload", "P")}
    # (Halo 2: its own jump; reload, which it does not name, [controls]' - the player's P)
    assert binding(2, "controls.jump", "controls.reload") == {
        "controls.jump": ("controls_halo2.jump", "Left Alt"), "controls.reload": ("controls.reload", "P")}
    # (Halo 3: nothing of Halo 2's)
    assert binding(3, "controls.jump") == {"controls.jump": ("controls.jump", "Space")}
    # (not one of [controls]': itself)
    assert binding(2, "input.mouse_sensitivity")["input.mouse_sensitivity"][0] == "input.mouse_sensitivity"


def test_the_keys_are_read_through_the_fallback():
    """xinput_sdl.c reads each action's keys from the setting in force
    (binding_setting), never from binding_settings directly"""
    text = XINPUT.read_text(encoding="latin-1")
    assert "config_game_binding(halo2_mode_game(), binding_settings[action])" in text
    direct = re.findall(r"config_string\(binding_settings\[|binding_read\(binding_settings\[", text)
    assert not direct
    # (the games' own actions keep their own settings)
    for name in ("controls_halo2.dual_wield", "controls_halo3.dual_wield", "controls_halo3.equipment",
                 "controls_halo2.reload_left", "controls_halo3.reload_left"):
        assert f'"{name}"' in text and f'"{name}"' in CONFIG.read_text(encoding="latin-1")
