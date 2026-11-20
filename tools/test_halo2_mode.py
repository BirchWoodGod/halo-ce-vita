"""Halo 2 mode (port/linux/game/halo2_mode.c), an early look: off unless
picked, compiled in only with HALO_HALO2, and every call the engine makes into
it behind that define, so a build without it (configure.py --no-halo2, and
every build but the 32-bit Linux one for now) compiles as it did. The mode is
listed in the setup screen's Play list, plays offline only, and writes its
level files in the save folder's cache, never in the data root.

These read the source."""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MODE = ROOT / "port" / "linux" / "game" / "halo2_mode.c"
LEVEL_HEADER = ROOT / "port" / "linux" / "game" / "halo2" / "h2_level.h"
LAUNCHER = ROOT / "port" / "linux" / "src" / "launcher.c"
SERVER = ROOT / "source" / "networking" / "network_server_manager.c"
CLIENT = ROOT / "source" / "networking" / "network_client_manager.c"
LINUX64 = ROOT / "tools" / "linux64_build.py"


def read(path):
    return path.read_text(encoding="latin-1")


def guarded_lines(text):
    """the lines inside an #ifdef/#if that names HALO_HALO2 (nested blocks
    counted, #else leaving it)"""
    inside = []
    stack = []
    for line in text.splitlines():
        stripped = line.strip()
        if stripped.startswith("#if"):
            stack.append("HALO_HALO2" in stripped and "!" not in stripped)
        elif stripped.startswith("#else") or stripped.startswith("#elif"):
            if stack:
                stack[-1] = False
        elif stripped.startswith("#endif"):
            if stack:
                stack.pop()
        inside.append(any(stack))
    return inside


def test_every_engine_call_into_the_mode_is_behind_the_define():
    calls = re.compile(r"\bhalo2_mode_\w+\s*\(")
    checked = 0
    for path in list((ROOT / "source").rglob("*.c")) + list((ROOT / "port" / "linux" / "src").glob("*.c")):
        text = read(path)
        if not calls.search(text):
            continue
        guarded = guarded_lines(text)
        for number, line in enumerate(text.splitlines()):
            if calls.search(line) and not line.lstrip().startswith(("/*", "*")):
                assert guarded[number], f"{path.relative_to(ROOT)}:{number + 1} calls the mode outside #ifdef HALO_HALO2"
                checked += 1
    assert checked >= 5


def test_the_mode_is_off_without_the_define_and_unless_picked():
    text = read(MODE)
    active = text[text.index("boolean halo2_mode_active("):]
    active = active[:active.index("\n}\n")]
    assert "#if !defined(HALO_HALO2)" in active and "return FALSE;" in active
    assert 'config_string("game.pack_menus")' in active


def test_the_play_list_has_it_by_its_files():
    text = read(LAUNCHER)
    guarded = guarded_lines(text)
    lines = text.splitlines()
    entry = [number for number, line in enumerate(lines) if '"Halo 2 (early)"' in line]
    assert entry and all(guarded[number] for number in entry)
    assert "halo2_files_folder(NULL" in lines[entry[0]]


def test_offline_only():
    assert "halo2_mode_remote_machine_refused()" in read(SERVER)
    assert "halo2_mode_join_refused(" in read(CLIENT)
    text = read(MODE)
    assert "JOIN_FAILED_TITLE" in text and "platform_show_message" in text


def test_level_files_go_to_the_save_folder_cache():
    text = read(LEVEL_HEADER)
    folder = re.search(r'#define H2_LEVEL_FOLDER "([^"]+)"', text).group(1)
    assert folder.lower().startswith("z:")
    level = read(ROOT / "port" / "linux" / "game" / "halo2" / "h2_level.c")
    assert 'CreateDirectoryA("d:' not in level


def test_the_64_bit_build_leaves_it_out_for_now():
    assert re.search(r"halo2=False", read(LINUX64))
